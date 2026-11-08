#pragma once

#include "SDK/Engine_classes.hpp"
#include "vr_hand.hpp"

namespace SDK {
class A_BP_VRBody_C;
class UMotionControllerComponent;
}

// The velocity of each hand, from the VR body's motion controller components, which UEVR moves
// with the controllers and which hold what the hand holds.
//
// Every engine tick reads each controller's world location. The velocity is the move since the
// tick before, divided by the tick time. It is measured in the world, so it includes the pawn's
// own movement. The game camera is no reference for this: the mod attaches it to the right hand
// or to the weapon barrel.
class VRHandMotion final
{
public:
    // Called once per engine tick.
    static void sample(SDK::A_BP_VRBody_C* vr_body, float delta);

    // Forgets both hands, for example after a level change.
    static void reset();

    // The hand's motion controller component, or nullptr without a VR body.
    static SDK::UMotionControllerComponent* controller(SDK::A_BP_VRBody_C* vr_body, VRHand hand);

    // The hand's velocity over the last tick, in world units per second. Zero until the hand has
    // two samples.
    static SDK::FVector velocity(VRHand hand);

private:
    struct HandSample {
        bool has_location{ false };
        SDK::FVector location{};
        SDK::FVector velocity{};
    };

    static void sample_hand(SDK::A_BP_VRBody_C* vr_body, VRHand hand, float delta);
    static HandSample& hand_sample(VRHand hand);

    static SDK::A_BP_VRBody_C* s_vr_body;
    static HandSample s_left;
    static HandSample s_right;
};
