#include "vr_projectile_trace.hpp"

#include "SDK/Niagara_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"

#include "uevr/API.hpp"

using namespace SDK;
using namespace uevr;

bool VRProjectileTrace::s_active_left{ false };
bool VRProjectileTrace::s_active_right{ false };

namespace {

// The real grenade has 0.01 linear damping and PhysX steps it once per frame, so it lands up to
// about 2 % shorter than the exact arc. A slightly slower launch makes the path match it better.
// The mine has the same damping.
constexpr float kLaunchSpeedScale = 0.99f;

FName view_position_name() {
    static const FName name = UKismetStringLibrary::Conv_StringToName(L"ViewPosition");
    return name;
}

E_ENUM_VRHand bp_hand(VRHand hand) {
    return hand == VRHand::Left ? E_ENUM_VRHand::Left : E_ENUM_VRHand::Right;
}

} // namespace

void VRProjectileTrace::handle_tick(const ThrowContext& context) {
    try {
        update_hand(context, VRHand::Left);
        update_hand(context, VRHand::Right);
    }
    catch (...) {
        API::get()->log_error("[vr_projectile_trace][handle_tick] Exception");
    }
}

void VRProjectileTrace::stop(const ThrowContext& context) {
    stop_hand(context, VRHand::Left);
    stop_hand(context, VRHand::Right);
}

void VRProjectileTrace::reset() {
    s_active_left = false;
    s_active_right = false;
}

void VRProjectileTrace::update_hand(const ThrowContext& context, VRHand hand) {
    const std::optional<VRAimedThrow::Launch> launch = VRAimedThrow::hot_launch(context, hand);
    UNiagaraComponent* hand_trail = launch ? trail(context, hand) : nullptr;
    if (hand_trail == nullptr) {
        stop_hand(context, hand);
        return;
    }
    if (!active(hand)) {
        start(context, hand);
    }
    apply_view_position(context, hand_trail);
    context.vr_body->ProjectileTrace(bp_hand(hand), launch->start, launch->velocity * kLaunchSpeedScale, launch->gravity_z);
}

// StartProjectileTrace shows the trail and reinitializes its system, so every path starts with
// one fresh beam.
void VRProjectileTrace::start(const ThrowContext& context, VRHand hand) {
    active(hand) = true;
    context.vr_body->StartProjectileTrace(bp_hand(hand));
    API::get()->log_warn("[vr_projectile_trace][start] %s hand's throw path shown", VRControllers::hand_name(hand));
}

void VRProjectileTrace::stop_hand(const ThrowContext& context, VRHand hand) {
    if (!active(hand)) {
        return;
    }
    active(hand) = false;
    if (UKismetSystemLibrary::IsValid(context.vr_body)) {
        context.vr_body->StopProjectileTrace(bp_hand(hand));
    }
    API::get()->log_warn("[vr_projectile_trace][stop] %s hand's throw path hidden", VRControllers::hand_name(hand));
}

// The head, from which the emitter measures each point's distance for its width. The trail
// simulates in its own space, so the head goes there too.
void VRProjectileTrace::apply_view_position(const ThrowContext& context, UNiagaraComponent* hand_trail) {
    USceneComponent* head = context.vr_body->HMDComponent();
    if (head == nullptr) {
        return;
    }
    const FVector local_head = UKismetMathLibrary::InverseTransformLocation(
        hand_trail->K2_GetComponentToWorld(), head->K2_GetComponentLocation());
    hand_trail->SetVectorParameter(view_position_name(), local_head);
}

UNiagaraComponent* VRProjectileTrace::trail(const ThrowContext& context, VRHand hand) {
    if (context.vr_body == nullptr) {
        return nullptr;
    }
    return hand == VRHand::Left ? context.vr_body->ExplosiveProjectileTraceLeft() : context.vr_body->ExplosiveProjectileTraceRight();
}

bool& VRProjectileTrace::active(VRHand hand) {
    return hand == VRHand::Left ? s_active_left : s_active_right;
}
