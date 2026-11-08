#include "vr_hand_motion.hpp"

#include "SDK/HeadMountedDisplay_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"

using namespace SDK;

A_BP_VRBody_C* VRHandMotion::s_vr_body{ nullptr };
VRHandMotion::HandSample VRHandMotion::s_left{};
VRHandMotion::HandSample VRHandMotion::s_right{};

// A new VR body means new controller components; a move from the old ones would be a jump.
void VRHandMotion::sample(A_BP_VRBody_C* vr_body, float delta) {
    if (vr_body != s_vr_body) {
        reset();
        s_vr_body = vr_body;
    }
    if (vr_body == nullptr || delta <= 0.f) {
        return;
    }
    sample_hand(vr_body, VRHand::Left, delta);
    sample_hand(vr_body, VRHand::Right, delta);
}

void VRHandMotion::reset() {
    s_left = {};
    s_right = {};
}

UMotionControllerComponent* VRHandMotion::controller(A_BP_VRBody_C* vr_body, VRHand hand) {
    if (vr_body == nullptr) {
        return nullptr;
    }
    return hand == VRHand::Left ? vr_body->MotionControllerLeft() : vr_body->MotionControllerRight();
}

FVector VRHandMotion::velocity(VRHand hand) {
    return hand_sample(hand).velocity;
}

void VRHandMotion::sample_hand(A_BP_VRBody_C* vr_body, VRHand hand, float delta) {
    UMotionControllerComponent* component = controller(vr_body, hand);
    if (component == nullptr) {
        return;
    }
    HandSample& current = hand_sample(hand);
    const FVector location = component->K2_GetComponentLocation();
    current.velocity = current.has_location ? (location - current.location) * (1.f / delta) : FVector{};
    current.location = location;
    current.has_location = true;
}

VRHandMotion::HandSample& VRHandMotion::hand_sample(VRHand hand) {
    return hand == VRHand::Left ? s_left : s_right;
}
