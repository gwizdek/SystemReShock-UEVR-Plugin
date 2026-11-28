#include "vr_headlamp.hpp"

#include <algorithm>
#include <atomic>
#include <iterator>

#include "SDK/HARDWARE_VisionUnit_Base_classes.hpp"
#include "SDK/PAWN_Hacker_Implant_classes.hpp"
#include "SDK/WIDGET_HardwareButton_classes.hpp"
#include "SDK/WIDGET_PlayerHUD_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"
#include "BridgeSDK/_BP_HandInteractionComponent_classes.hpp"
#include "BridgeSDK/_ENUM_VRHandPose_structs.hpp"

#include "uevr/API.hpp"
#include "pickup_glint.hpp"
#include "plugin_utils.hpp"
#include "vr_controllers.hpp"

using namespace SDK;
using namespace uevr;

namespace {

// Where the light hangs: on the lamp, or on PlayerCamera while the left hand is on a weapon grip.
enum class LightMount { None, Lamp, Camera };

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

// The hand's pose blend counts as full from here, in case it stops just short of 1.0.
constexpr float kFullPoseWeight = 0.999f;

constexpr E_ENUM_VRHandPose kWeaponGripPoses[] = {
    E_ENUM_VRHandPose::GenericGunGrip,
    E_ENUM_VRHandPose::AssaultRifleHandguard,
    E_ENUM_VRHandPose::LaserRapierGrip,
    E_ENUM_VRHandPose::PipeGrip,
    E_ENUM_VRHandPose::SkorpionRifleHandguard,
};

bool g_on = false;
bool g_dimmed = false;
LightMount g_mount = LightMount::None;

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

bool is_on_weapon_grip(const GameContext& context) {
    U_BP_HandInteractionComponent_C* hand = get_hand_interaction(context, VRHand::Left);
    if (!UKismetSystemLibrary::IsValid(hand)) {
        return false;
    }
    const E_ENUM_VRHandPose pose = hand->InteractionPose();
    const bool grip = std::find(std::begin(kWeaponGripPoses), std::end(kWeaponGripPoses), pose) != std::end(kWeaponGripPoses);
    return grip && hand->InteractionPoseWeight() >= kFullPoseWeight;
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
    g_mount = LightMount::Lamp;
}

// Keeps the light where it is, in front of the lamp: on a full grip the left hand is held at the weapon,
// so the lamp and the weapon move together.
void mount_on_camera(const GameContext& context, USpotLightComponent* light) {
    if (context.pawn == nullptr || !UKismetSystemLibrary::IsValid(context.pawn->PlayerCamera)) {
        return;
    }
    light->K2_AttachToComponent(
        context.pawn->PlayerCamera,
        UKismetStringLibrary::Conv_StringToName(L"None"),
        EAttachmentRule::KeepWorld,
        EAttachmentRule::KeepWorld,
        EAttachmentRule::KeepWorld,
        false
    );
    light->K2_SetRelativeRotation(kLightRotation, false, nullptr, true);
    g_mount = LightMount::Camera;
}

void aim(const GameContext& context, USpotLightComponent* light) {
    const LightMount wanted = is_on_weapon_grip(context) ? LightMount::Camera : LightMount::Lamp;
    if (wanted == g_mount) {
        return;
    }
    if (wanted == LightMount::Camera) {
        mount_on_camera(context, light);
    }
    else {
        mount_on_lamp(context, light, read_lamp_transform());
    }
    API::get()->log_warn("[vr_headlamp][aim] light on the %s", g_mount == LightMount::Camera ? "weapon" : "lamp");
}

// Places the lamp, and the light when it hangs on the lamp.
void apply_lamp_transform(const GameContext& context) {
    const LampTransform lamp = read_lamp_transform();
    if (UStaticMeshComponent* mesh = lamp_mesh(context)) {
        mesh->K2_SetRelativeLocationAndRotation(lamp.location, lamp.rotation, false, nullptr, true);
        mesh->SetRelativeScale3D({ lamp.scale, lamp.scale, lamp.scale });
    }
    USpotLightComponent* light = headlamp_light(context);
    if (light != nullptr && g_mount != LightMount::Camera) {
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
    g_mount = LightMount::None;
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

const char* VRHeadlamp::light_mount_name() {
    switch (g_mount) {
    case LightMount::Lamp: return "lamp";
    case LightMount::Camera: return "weapon";
    default: return "none";
    }
}

void VRHeadlamp::set_dimmed(const GameContext& context, bool dimmed) {
    g_dimmed = dimmed;
    USpotLightComponent* light = headlamp_light(context);
    if (g_on && light != nullptr) {
        light->SetAttenuationRadius(dimmed ? kDimmedAttenuationRadius : kAttenuationRadius);
    }
}
