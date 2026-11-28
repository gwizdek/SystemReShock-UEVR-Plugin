#include "vr_headlamp.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>

#include "SDK/HARDWARE_VisionUnit_Base_classes.hpp"
#include "SDK/PAWN_Hacker_Implant_classes.hpp"
#include "SDK/WIDGET_HardwareButton_classes.hpp"
#include "SDK/WIDGET_PlayerHUD_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"
#include "BridgeSDK/_BP_HandInteractionComponent_classes.hpp"
#include "BridgeSDK/_BP_InteractionSourceComponent_classes.hpp"
#include "BridgeSDK/_ENUM_InteractionSourceType_structs.hpp"

#include "uevr/API.hpp"
#include "pickup_glint.hpp"
#include "plugin_utils.hpp"
#include "vr_controllers.hpp"

using namespace SDK;
using namespace uevr;

namespace {

struct LampTransform {
    FVector location;
    FRotator rotation;
    float scale;
    float light_forward;
};

constexpr const wchar_t* kHandBone = L"LeftHand";

// The custom primitive data index the lamp's material reads its glow from.
constexpr int kEmissiveStrengthIndex = 5;

// The game's own roll of the light. It turns the light function (the cookie), not the beam.
constexpr FRotator kLightRotation{ 0.f, 0.f, 90.f };

// The plugin's light settings. The game's headlamp sets intensity 1500 with inverse squared
// falloff; this light is narrower and reaches further.
constexpr float kIntensity = 5.f;
constexpr float kAttenuationRadius = 4000.f;
constexpr float kDimmedAttenuationRadius = 1.f;
constexpr float kEnergyDrain = 0.1f;

bool g_on = false;
bool g_dimmed = false;
// True while the light's direction blends toward the weapon (blend_light).
bool g_blending = false;
// The blend's weight for the plugin window, or a negative value while it does not blend.
float g_blend_weight = -1.f;
// Ticks in a row the blend kept its last weight because the hand had no weapon grip source.
int g_grace_ticks = 0;

// Releasing the grip button on a weapon grip runs the hand's TryRelease, which clears its
// ActiveInteractionSource; the hand's next tick (HandleInteractionSources) channels the grip
// again. The plugin's tick in between would turn the light to the hand for one tick, so the
// blend keeps its last weight for up to this many ticks before it ends.
constexpr int kGraceTicks = 3;

// Written by the plugin window on the render thread, read here on the game thread.
HeadlampTuning g_tuning{};
std::atomic<bool> g_lamp_update_requested{ false };

LampTransform read_lamp_transform() {
    const HeadlampTuning tuning = g_tuning;
    return {
        .location = { tuning.location[0], tuning.location[1], tuning.location[2] },
        .rotation = { tuning.rotation[0], tuning.rotation[1], tuning.rotation[2] },
        .scale = std::clamp(tuning.scale, 0.05f, 2.f),
        .light_forward = tuning.light_forward,
    };
}

USpotLightComponent* headlamp_light(const GameContext& context) {
    if (!PluginUtils::is_a<APAWN_Hacker_Implant_C>(context.pawn)) {
        return nullptr;
    }
    USpotLightComponent* light = static_cast<APAWN_Hacker_Implant_C*>(context.pawn)->HeadlampLight;
    return UKismetSystemLibrary::IsValid(light) ? light : nullptr;
}

UStaticMeshComponent* lamp_mesh(const GameContext& context) {
    if (!UKismetSystemLibrary::IsValid(context.vr_body)) {
        return nullptr;
    }
    UStaticMeshComponent* mesh = context.vr_body->HeadlampMesh();
    return UKismetSystemLibrary::IsValid(mesh) ? mesh : nullptr;
}

// The lamp glows while the light is on.
void set_indicator(const GameContext& context, bool on) {
    if (UStaticMeshComponent* mesh = lamp_mesh(context)) {
        mesh->SetCustomPrimitiveDataFloat(kEmissiveStrengthIndex, on ? g_tuning.indicator_strength : 0.f);
    }
}

// The installed vision unit of either version, as the HUD's vision unit button holds it. The
// game sets the button's item on every hardware bag change.
UITEM_HardwareBase_C* vision_unit(UWIDGET_PlayerHUD_C* neural_hud) {
    if (!UKismetSystemLibrary::IsValid(neural_hud)) {
        return nullptr;
    }
    UWIDGET_HardwareButton_C* button = neural_hud->WIDGET_HardwareButton_VisionUnit;
    if (!UKismetSystemLibrary::IsValid(button) || !UKismetSystemLibrary::IsValid(button->HardwareItem)) {
        return nullptr;
    }
    return button->HardwareItem;
}

// The left hand's pose weight while it channels a weapon's offhand grip, or a negative value.
// The hand's Blueprint (HandleInteractionSources) channels the nearest source as soon as the
// hand is near it, with or without the grip button, and raises the weight from 0 at the
// source's outer distance to 1 at its inner distance; snapped, the weight is 1. The source's
// type tells a weapon grip; the pose does not, since the minipistol and the magnum use the
// hand's general Grab pose for their grip.
float weapon_grip_weight(const GameContext& context) {
    U_BP_HandInteractionComponent_C* hand = get_hand_interaction(context, VRHand::Left);
    if (!UKismetSystemLibrary::IsValid(hand) || !hand->IsChannelingInteractionSource()) {
        return -1.f;
    }
    U_BP_InteractionSourceComponent_C* source = hand->ActiveInteractionSource();
    if (!UKismetSystemLibrary::IsValid(source)) {
        return -1.f;
    }
    const E_ENUM_InteractionSourceType type = source->Type();
    if (type != E_ENUM_InteractionSourceType::GunOffhandGrip && type != E_ENUM_InteractionSourceType::MeleeOffhandGrip) {
        return -1.f;
    }
    return std::clamp(hand->InteractionPoseWeight(), 0.f, 1.f);
}

void apply_light_settings(USpotLightComponent* light) {
    light->SetInnerConeAngle(2.f);
    light->SetOuterConeAngle(12.f);
    light->bUseInverseSquaredFalloff = false;
    light->SetIntensity(kIntensity);
    light->SetAttenuationRadius(g_dimmed ? kDimmedAttenuationRadius : kAttenuationRadius);
    light->SetLightFunctionFadeDistance(0.f);
    light->SetLightFalloffExponent(10.f);
    light->SetVolumetricScatteringIntensity(0.1f);
    light->SetCastShadows(true);
}

void set_energy_drain(UITEM_HardwareBase_C* unit) {
    if (PluginUtils::is_a<UHARDWARE_VisionUnit_Base_C>(unit)) {
        static_cast<UHARDWARE_VisionUnit_Base_C*>(unit)->EnergyDrainModData.Value = kEnergyDrain;
    }
}

void switch_light(const GameContext& context, USpotLightComponent* light, UITEM_HardwareBase_C* unit, bool on) {
    g_on = on;
    set_indicator(context, on);
    if (on) {
        apply_light_settings(light);
        set_energy_drain(unit);
    }
    else {
        light->SetIntensity(0.f);
    }
    API::get()->log_warn("[vr_headlamp][switch_light] %s", on ? "on" : "off");
}

void mount_on_lamp(const GameContext& context, USpotLightComponent* light, const LampTransform& lamp) {
    if (!UKismetSystemLibrary::IsValid(context.vr_body)) {
        return;
    }
    light->K2_AttachToComponent(
        context.vr_body->VRBodyMesh(),
        UKismetStringLibrary::Conv_StringToName(kHandBone),
        EAttachmentRule::SnapToTarget,
        EAttachmentRule::SnapToTarget,
        EAttachmentRule::KeepWorld,
        false
    );
    const FVector location{ lamp.location.X + lamp.light_forward, lamp.location.Y, lamp.location.Z };
    light->K2_SetRelativeLocationAndRotation(location, kLightRotation, false, nullptr, true);
}

// Turns the light between the left hand's forward (weight 0) and PlayerCamera's (weight 1): the
// weapon's barrel with its own pitch, or the right controller for the pipe. The light keeps its
// place on the hand and its own roll.
bool blend_light(const GameContext& context, USpotLightComponent* light, float weight) {
    if (context.pawn == nullptr || !UKismetSystemLibrary::IsValid(context.pawn->PlayerCamera)
        || !UKismetSystemLibrary::IsValid(context.vr_body)) {
        return false;
    }
    static const FName hand_bone = UKismetStringLibrary::Conv_StringToName(kHandBone);
    const FRotator hand = context.vr_body->VRBodyMesh()->GetSocketRotation(hand_bone);
    const FRotator weapon = context.pawn->PlayerCamera->K2_GetComponentRotation();
    const FRotator blended = UKismetMathLibrary::RLerp(hand, weapon, weight, true);
    light->K2_SetWorldRotation(UKismetMathLibrary::ComposeRotators(kLightRotation, blended), false, nullptr, true);
    return true;
}

// The pose weight eased out: (1 - e^(-k w)) / (1 - e^(-k)), with k the tuning's blend curve.
float ease_out(float weight) {
    const float k = g_tuning.blend_curve;
    if (k < 0.01f) {
        return weight;
    }
    return (1.f - std::exp(-k * weight)) / (1.f - std::exp(-k));
}

void stop_blending(USpotLightComponent* light) {
    light->K2_SetRelativeRotation(kLightRotation, false, nullptr, true);
    g_blending = false;
    g_blend_weight = -1.f;
    g_grace_ticks = 0;
}

// The blend's weight this tick: the eased pose weight, the last weight for a few ticks while the
// hand briefly has no weapon grip source (kGraceTicks), or a negative value.
float blend_weight(const GameContext& context) {
    const float pose_weight = weapon_grip_weight(context);
    if (pose_weight >= 0.f) {
        g_grace_ticks = 0;
        return ease_out(pose_weight);
    }
    if (g_blending && ++g_grace_ticks <= kGraceTicks) {
        return g_blend_weight;
    }
    return -1.f;
}

// Each tick while the light is on. While the left hand channels a weapon grip the direction
// blends by its pose weight; when that ends, the light points along the hand again.
void aim(const GameContext& context, USpotLightComponent* light) {
    const float weight = blend_weight(context);
    const bool blending = weight >= 0.f && blend_light(context, light, weight);
    if (blending != g_blending) {
        API::get()->log_warn("[vr_headlamp][aim] %s", blending ? "blending toward the weapon" : "along the left hand");
    }
    if (!blending && g_blending) {
        stop_blending(light);
        return;
    }
    g_blending = blending;
    g_blend_weight = blending ? weight : -1.f;
}

// Places the lamp, and the light in front of it.
void apply_lamp_transform(const GameContext& context) {
    const LampTransform lamp = read_lamp_transform();
    if (UStaticMeshComponent* mesh = lamp_mesh(context)) {
        mesh->K2_SetRelativeLocationAndRotation(lamp.location, lamp.rotation, false, nullptr, true);
        mesh->SetRelativeScale3D({ lamp.scale, lamp.scale, lamp.scale });
    }
    if (USpotLightComponent* light = headlamp_light(context)) {
        mount_on_lamp(context, light, lamp);
    }
    set_indicator(context, g_on);
    API::get()->log_warn("[vr_headlamp][apply_lamp_transform] lamp at (%.1f, %.1f, %.1f), rotation (%.1f, %.1f, %.1f), scale %.2f, light %.1f in front",
        lamp.location.X, lamp.location.Y, lamp.location.Z,
        lamp.rotation.Pitch, lamp.rotation.Yaw, lamp.rotation.Roll, lamp.scale, lamp.light_forward);
}

} // namespace

void VRHeadlamp::initialize(const GameContext& context) {
    g_on = false;
    g_dimmed = false;
    g_blending = false;
    g_blend_weight = -1.f;
    g_grace_ticks = 0;
    g_lamp_update_requested = false;
    try {
        apply_lamp_transform(context);
        PickupGlint::stop(lamp_mesh(context), "headlamp");
    }
    catch (...) {
        API::get()->log_error("[vr_headlamp][initialize] Exception");
    }
}

void VRHeadlamp::update(const GameContext& context, UWIDGET_PlayerHUD_C* neural_hud) {
    try {
        if (g_lamp_update_requested.exchange(false)) {
            apply_lamp_transform(context);
        }
        USpotLightComponent* light = headlamp_light(context);
        if (light == nullptr) {
            return;
        }
        UITEM_HardwareBase_C* unit = vision_unit(neural_hud);
        const bool on = unit != nullptr && unit->IsActivated;
        if (on != g_on) {
            switch_light(context, light, unit, on);
        }
        else if (on && light->Intensity != kIntensity) {
            // The game set its own intensity again, for example the headlamp's 1500.
            apply_light_settings(light);
        }
        if (g_on) {
            aim(context, light);
        }
        else if (g_blending) {
            stop_blending(light);
        }
    }
    catch (...) {
        API::get()->log_error("[vr_headlamp][update] Exception");
    }
}

HeadlampTuning& VRHeadlamp::tuning() {
    return g_tuning;
}

void VRHeadlamp::request_lamp_update() {
    g_lamp_update_requested = true;
}

bool VRHeadlamp::is_on() {
    return g_on;
}

float VRHeadlamp::weapon_blend() {
    return g_blend_weight;
}

void VRHeadlamp::set_dimmed(const GameContext& context, bool dimmed) {
    g_dimmed = dimmed;
    USpotLightComponent* light = headlamp_light(context);
    if (g_on && light != nullptr) {
        light->SetAttenuationRadius(dimmed ? kDimmedAttenuationRadius : kAttenuationRadius);
    }
}
