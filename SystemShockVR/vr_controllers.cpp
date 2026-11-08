#include "vr_controllers.hpp"

#include "SDK/HeadMountedDisplay_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"

using namespace SDK;

A_BP_VRBody_C* VRControllers::s_vr_body{ nullptr };
ControllerState VRControllers::s_left{};
ControllerState VRControllers::s_right{};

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
    current.velocity = current.valid ? (location - current.location) * (1.f / delta) : FVector{};
    current.angular_velocity = current.valid ? angular_velocity(current.axes, axes, delta) : FVector{};
    current.location = location;
    current.axes = axes;
    current.valid = true;
}

ControllerState& VRControllers::state(VRHand hand) {
    return hand == VRHand::Left ? s_left : s_right;
}
