#include "vr_projectile_trace.hpp"

#include "SDK/Niagara_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"

#include "uevr/API.hpp"

using namespace SDK;
using namespace uevr;

bool VRProjectileTrace::s_active{ false };

namespace {

// The real grenade has 0.01 linear damping and PhysX steps it once per frame, so it lands up to
// about 2 % shorter than the exact arc. A slightly slower launch makes the path match it better.
// The mine has the same damping.
constexpr float kLaunchSpeedScale = 0.99f;

FName view_position_name() {
    static const FName name = UKismetStringLibrary::Conv_StringToName(L"ViewPosition");
    return name;
}

} // namespace

void VRProjectileTrace::handle_tick(const ThrowContext& context) {
    try {
        const std::optional<VRAimedThrow::Launch> launch = VRAimedThrow::hot_launch(context);
        if (!launch) {
            stop(context);
            return;
        }
        if (!s_active) {
            start(context);
        }
        apply_view_position(context);
        context.vr_body->ProjectileTrace(launch->start, launch->velocity * kLaunchSpeedScale, launch->gravity_z);
    }
    catch (...) {
        API::get()->log_error("[vr_projectile_trace][handle_tick] Exception");
    }
}

void VRProjectileTrace::stop(const ThrowContext& context) {
    if (!s_active) {
        return;
    }
    s_active = false;
    if (UKismetSystemLibrary::IsValid(context.vr_body)) {
        context.vr_body->StopProjectileTrace();
    }
    API::get()->log_warn("[vr_projectile_trace][stop] Throw path hidden");
}

void VRProjectileTrace::reset() {
    s_active = false;
}

// The head, from which the emitter measures each point's distance for its width.
void VRProjectileTrace::apply_view_position(const ThrowContext& context) {
    UNiagaraComponent* trail = context.vr_body->ExplosiveProjectileTrace();
    USceneComponent* head = context.vr_body->HMDComponent();
    if (trail == nullptr || head == nullptr) {
        return;
    }
    trail->SetVectorParameter(view_position_name(), head->K2_GetComponentLocation());
}

// StartProjectileTrace shows the trail and reinitializes its system, so every path starts with
// one fresh beam.
void VRProjectileTrace::start(const ThrowContext& context) {
    s_active = true;
    context.vr_body->StartProjectileTrace();
    API::get()->log_warn("[vr_projectile_trace][start] Throw path shown");
}
