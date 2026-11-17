#include "vr_projectile_trace.hpp"

#include <cstring>

#include "SDK/Niagara_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"

#include "uevr/API.hpp"
#include "vr_aimed_throw.hpp"
#include "vr_settings.hpp"

using namespace SDK;
using namespace uevr;

bool VRProjectileTrace::s_active{ false };
ProjectileTraceStyle VRProjectileTrace::s_style{};
ProjectileTraceStyle VRProjectileTrace::s_applied{};
std::atomic<bool> VRProjectileTrace::s_loaded{ false };
std::atomic<bool> VRProjectileTrace::s_save_requested{ false };

namespace {

// The real grenade has 0.01 linear damping and PhysX steps it once per frame, so it lands up to
// about 2 % shorter than the exact arc. A slightly slower launch makes the path match it better.
constexpr float kLaunchSpeedScale = 0.99f;

bool same_style(const ProjectileTraceStyle& a, const ProjectileTraceStyle& b) {
    return std::memcmp(&a, &b, sizeof(ProjectileTraceStyle)) == 0;
}

} // namespace

void VRProjectileTrace::handle_tick(const ThrowContext& context) {
    try {
        sync_settings();
        const std::optional<VRAimedThrow::Launch> launch = VRAimedThrow::hot_grenade_launch(context);
        if (!launch) {
            stop(context);
            return;
        }
        if (!s_active) {
            start(context);
        }
        apply_style(context);
        context.vr_body->ProjectileTrace(launch->start, launch->velocity * kLaunchSpeedScale);
    }
    catch (...) {
        API::get()->log_error("[vr_projectile_trace][handle_tick] Exception");
    }
}

void VRProjectileTrace::stop(const ThrowContext& context) {
    sync_settings();
    if (!s_active) {
        return;
    }
    s_active = false;
    if (UKismetSystemLibrary::IsValid(context.vr_body)) {
        context.vr_body->StopProjectileTrace();
    }
    API::get()->log_warn("[vr_projectile_trace][stop] Grenade path hidden");
}

void VRProjectileTrace::reset() {
    s_active = false;
}

ProjectileTraceStyle& VRProjectileTrace::style() {
    return s_style;
}

bool VRProjectileTrace::style_loaded() {
    return s_loaded;
}

void VRProjectileTrace::request_save() {
    s_save_requested = true;
}

// On the game thread: reads the style once, and writes it when the plugin window asked.
void VRProjectileTrace::sync_settings() {
    if (!s_loaded) {
        const VRSettings::Rgb color = VRSettings::projectile_trace_color();
        s_style = { { color.r, color.g, color.b }, VRSettings::projectile_trace_brightness() };
        s_loaded = true;
    }
    if (!s_save_requested.exchange(false)) {
        return;
    }
    const ProjectileTraceStyle saved = s_style;
    VRSettings::set(VRSettings::kMinesGrenades, "projectile_trace_color",
        VRSettings::format_rgb({ saved.color[0], saved.color[1], saved.color[2] }));
    VRSettings::set(VRSettings::kMinesGrenades, "projectile_trace_brightness", std::to_string(saved.brightness));
    if (VRSettings::save()) {
        API::get()->log_warn("[vr_projectile_trace][sync_settings] Saved colour %.3f, %.3f, %.3f, brightness %.1f",
            saved.color[0], saved.color[1], saved.color[2], saved.brightness);
    }
}

// User.TraceColor of NS_ProjectileTrace, set when the style changed or the path starts.
void VRProjectileTrace::apply_style(const ThrowContext& context) {
    const ProjectileTraceStyle wanted = s_style;
    if (same_style(wanted, s_applied)) {
        return;
    }
    UNiagaraComponent* trail = context.vr_body->ExplosiveProjectileTrace();
    if (trail == nullptr) {
        return;
    }
    const float scale = wanted.brightness;
    trail->SetColorParameter(UKismetStringLibrary::Conv_StringToName(L"TraceColor"),
        { wanted.color[0] * scale, wanted.color[1] * scale, wanted.color[2] * scale, 1.f });
    s_applied = wanted;
}

void VRProjectileTrace::start(const ThrowContext& context) {
    s_active = true;
    s_applied = {};
    s_applied.brightness = -1.f;
    context.vr_body->StartProjectileTrace();
    API::get()->log_warn("[vr_projectile_trace][start] Grenade path shown");
}
