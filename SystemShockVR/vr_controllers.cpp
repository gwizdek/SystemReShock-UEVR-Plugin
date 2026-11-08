#include "vr_controllers.hpp"

#include <algorithm>

#include "SDK/HeadMountedDisplay_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"

using namespace SDK;

A_BP_VRBody_C* VRControllers::s_vr_body{ nullptr };
ControllerState VRControllers::s_left{};
ControllerState VRControllers::s_right{};
VRControllers::VelocityHistory VRControllers::s_left_history{};
VRControllers::VelocityHistory VRControllers::s_right_history{};
VelocitySmoothing VRControllers::s_smoothing{};

namespace {

FVector cross(const FVector& a, const FVector& b) {
    return FVector{ a.Y * b.Z - a.Z * b.Y, a.Z * b.X - a.X * b.Z, a.X * b.Y - a.Y * b.X };
}

ControllerAxes axes_of(USceneComponent* component) {
    return { component->GetForwardVector(), component->GetRightVector(), component->GetUpVector() };
}

// The rotation from one orientation to the next divided by the seconds between them. Half the
// sum of e x e' over the three axes is the rotation vector of a small turn.
FVector angular_velocity(const ControllerAxes& from, const ControllerAxes& to, float seconds) {
    const FVector sum = cross(from.forward, to.forward) + cross(from.right, to.right) + cross(from.up, to.up);
    return sum * (0.5f / seconds);
}

} // namespace

// A new VR body means new controller components; a move from the old ones would be a jump.
void VRControllers::update(A_BP_VRBody_C* vr_body, float delta) {
    update_tracking();
    if (vr_body != s_vr_body) {
        reset();
        s_vr_body = vr_body;
    }
    if (vr_body == nullptr || delta <= 0.f) {
        return;
    }
    read_motion(vr_body, VRHand::Left, delta);
    read_motion(vr_body, VRHand::Right, delta);
}

// Keeps the tracking state, which belongs to the runtime, not to the VR body.
void VRControllers::reset() {
    s_left = { .tracking = s_left.tracking };
    s_right = { .tracking = s_right.tracking };
    s_left_history = {};
    s_right_history = {};
}

const ControllerState& VRControllers::get(VRHand hand) {
    return state(hand);
}

UMotionControllerComponent* VRControllers::component(A_BP_VRBody_C* vr_body, VRHand hand) {
    if (vr_body == nullptr) {
        return nullptr;
    }
    return hand == VRHand::Left ? vr_body->MotionControllerLeft() : vr_body->MotionControllerRight();
}

VelocitySmoothing& VRControllers::smoothing() {
    return s_smoothing;
}

const char* VRControllers::hand_name(VRHand hand) {
    return hand == VRHand::Left ? "left" : "right";
}

void VRControllers::read_motion(A_BP_VRBody_C* vr_body, VRHand hand, float delta) {
    USceneComponent* controller = component(vr_body, hand);
    if (controller == nullptr) {
        return;
    }
    ControllerState& current = state(hand);
    const FVector location = controller->K2_GetComponentLocation();
    const ControllerAxes axes = axes_of(controller);
    current.raw_velocity = current.valid ? (location - current.location) * (1.f / delta) : FVector{};
    current.angular_velocity = current.valid ? angular_velocity(current.axes, axes, delta) : FVector{};
    if (current.valid) {
        record(history(hand), { current.raw_velocity, current.tracking == ControllerTrackingState::Tracked });
    }
    current.velocity = s_smoothing.enabled
        ? smoothed_velocity(history(hand), s_smoothing.ticks, current.raw_velocity)
        : current.raw_velocity;
    current.location = location;
    current.axes = axes;
    current.valid = true;
}

void VRControllers::record(VelocityHistory& history, const VelocitySample& sample) {
    history.samples[history.next] = sample;
    history.next = (history.next + 1) % kMaxSmoothingTicks;
    history.count = std::min(history.count + 1, kMaxSmoothingTicks);
}

// The average of the tracked samples among the last ticks. Samples the runtime reported as not
// tracked, or whose state is unknown, are left out. With none left, the raw velocity of this tick.
FVector VRControllers::smoothed_velocity(const VelocityHistory& history, int ticks, const FVector& raw) {
    const int window = std::min(std::clamp(ticks, kMinSmoothingTicks, kMaxSmoothingTicks), history.count);
    FVector sum{};
    int used = 0;
    for (int age = 1; age <= window; ++age) {
        const VelocitySample& sample = history.samples[(history.next - age + kMaxSmoothingTicks) % kMaxSmoothingTicks];
        if (sample.tracked) {
            sum = sum + sample.velocity;
            ++used;
        }
    }
    return used > 0 ? sum * (1.f / static_cast<float>(used)) : raw;
}

ControllerState& VRControllers::state(VRHand hand) {
    return hand == VRHand::Left ? s_left : s_right;
}

VRControllers::VelocityHistory& VRControllers::history(VRHand hand) {
    return hand == VRHand::Left ? s_left_history : s_right_history;
}
