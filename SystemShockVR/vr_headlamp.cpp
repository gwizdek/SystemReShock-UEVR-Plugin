#include "vr_headlamp.hpp"

#include <algorithm>
#include <atomic>

#include "SDK/HARDWARE_VisionUnit_Base_classes.hpp"
#include "SDK/PAWN_Hacker_Implant_classes.hpp"
#include "SDK/WIDGET_HardwareButton_classes.hpp"
#include "SDK/WIDGET_PlayerHUD_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"

#include "uevr/API.hpp"
#include "pickup_glint.hpp"
#include "plugin_utils.hpp"
#include "vr_headlamp_aim.hpp"
#include "vr_headlamp_mounts.hpp"

using namespace SDK;
using namespace uevr;

namespace {

// The custom primitive data index the lamp's material reads its glow from.
constexpr int kEmissiveStrengthIndex = 5;

// The plugin's light settings. The game's headlamp sets intensity 1500 with inverse squared
// falloff; this light is narrower and reaches further.
constexpr float kIntensity = 5.f;
constexpr float kAttenuationRadius = 4000.f;
constexpr float kDimmedAttenuationRadius = 1.f;
constexpr float kEnergyDrain = 0.1f;

bool g_on = false;
bool g_dimmed = false;
// Kept through level changes and save loads; the next start begins on the hand.
HeadlampMode g_mode = HeadlampMode::Hand;

// Written by the plugin window on the render thread, read here on the game thread.
HeadlampTuning g_tuning{};
std::atomic<bool> g_lamp_update_requested{ false };
std::atomic<bool> g_mode_toggle_requested{ false };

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

// Puts the light where the mode wants it: on the head, in front of the weapon while the left hand
// grips one, or on the hand.
void mount_light(const GameContext& context, USpotLightComponent* light) {
    if (g_mode == HeadlampMode::Head) {
        HeadlampMounts::on_head(context, light, g_tuning);
    }
    else if (VRHeadlampAim::is_on_weapon()) {
        HeadlampMounts::place_on_weapon(light, g_tuning);
    }
    else {
        HeadlampMounts::on_hand(context, light, g_tuning);
    }
}

// Places the lamp on the hand, and the light.
void apply_lamp_transform(const GameContext& context) {
    const HeadlampTuning& t = g_tuning;
    const float scale = std::clamp(t.scale, 0.05f, 2.f);
    if (UStaticMeshComponent* mesh = lamp_mesh(context)) {
        mesh->K2_SetRelativeLocationAndRotation({ t.location[0], t.location[1], t.location[2] },
            { t.rotation[0], t.rotation[1], t.rotation[2] }, false, nullptr, true);
        mesh->SetRelativeScale3D({ scale, scale, scale });
    }
    if (USpotLightComponent* light = headlamp_light(context)) {
        mount_light(context, light);
    }
    set_indicator(context, g_on);
    API::get()->log_warn("[vr_headlamp][apply_lamp_transform] lamp at (%.1f, %.1f, %.1f), rotation (%.1f, %.1f, %.1f), scale %.2f, light %.1f in front",
        t.location[0], t.location[1], t.location[2], t.rotation[0], t.rotation[1], t.rotation[2], scale, t.light_forward);
}

void switch_mode(const GameContext& context) {
    g_mode = g_mode == HeadlampMode::Hand ? HeadlampMode::Head : HeadlampMode::Hand;
    if (USpotLightComponent* light = headlamp_light(context)) {
        VRHeadlampAim::leave(context, light, g_tuning);
        mount_light(context, light);
    }
    API::get()->log_warn("[vr_headlamp][switch_mode] light on the %s", g_mode == HeadlampMode::Head ? "head" : "hand");
}

void update_light(const GameContext& context, USpotLightComponent* light, UWIDGET_PlayerHUD_C* neural_hud) {
    UITEM_HardwareBase_C* unit = vision_unit(neural_hud);
    const bool on = unit != nullptr && unit->IsActivated;
    if (on != g_on) {
        switch_light(context, light, unit, on);
    }
    else if (on && light->Intensity != kIntensity) {
        // The game set its own intensity again, for example the headlamp's 1500.
        apply_light_settings(light);
    }
    if (g_mode == HeadlampMode::Head) {
        return;
    }
    if (g_on) {
        VRHeadlampAim::update(context, light, g_tuning);
    }
    else {
        VRHeadlampAim::leave(context, light, g_tuning);
    }
}

} // namespace

void VRHeadlamp::initialize(const GameContext& context) {
    g_on = false;
    g_dimmed = false;
    VRHeadlampAim::reset();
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
        if (g_mode_toggle_requested.exchange(false)) {
            switch_mode(context);
        }
        if (USpotLightComponent* light = headlamp_light(context)) {
            update_light(context, light, neural_hud);
        }
    }
    catch (...) {
        API::get()->log_error("[vr_headlamp][update] Exception");
    }
}

void VRHeadlamp::toggle_mode(const GameContext& context) {
    try {
        switch_mode(context);
    }
    catch (...) {
        API::get()->log_error("[vr_headlamp][toggle_mode] Exception");
    }
}

void VRHeadlamp::request_mode_toggle() {
    g_mode_toggle_requested = true;
}

HeadlampMode VRHeadlamp::mode() {
    return g_mode;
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
    return g_mode == HeadlampMode::Hand ? VRHeadlampAim::weapon_blend() : -1.f;
}

bool VRHeadlamp::is_on_weapon() {
    return g_mode == HeadlampMode::Hand && VRHeadlampAim::is_on_weapon();
}

void VRHeadlamp::set_dimmed(const GameContext& context, bool dimmed) {
    g_dimmed = dimmed;
    USpotLightComponent* light = headlamp_light(context);
    if (g_on && light != nullptr) {
        light->SetAttenuationRadius(dimmed ? kDimmedAttenuationRadius : kAttenuationRadius);
    }
}
