#pragma once

#include "SDK/Engine_classes.hpp"
#include "vr_hand.hpp"
#include "vr_hand_spin.hpp"

namespace SDK {
class A_BP_VRBody_C;
class UMotionControllerComponent;
}

enum class ControllerTrackingState;

// What the hand did when it let go.
enum class HandRelease {
    // The throw vector was measured: velocity is the hand's.
    Tracked,
    // The hand was held still: velocity is about zero and the item drops.
    Still,
    // No usable throw vector: too few valid samples, or the hand travelled too little or too
    // slowly. Lost tracking on WMR moves the controller slowly and smoothly, so every sample
    // can pass the checks while the hand's real motion is unknown.
    LostTracking,
};

// How a hand moved when it let go.
struct HandThrowMotion {
    HandRelease kind{ HandRelease::LostTracking };
    // World units per second, turned forward by the hand's spin (VRHandSpin).
    SDK::FVector velocity{};
    // How far the spin turned the vector, in degrees.
    float lead_degrees{ 0.f };
    // Samples the throw vector was built from.
    int valid_samples{ 0 };
    // Path length of the controller over the valid samples, in world units.
    float travel{ 0.f };
    // Tracking was lost before the release; velocity is the vector from before the loss.
    bool lost{ false };
    // Every sample had the runtime's tracking state (ControllerTracking), so the travel and
    // speed checks were not needed.
    bool runtime_tracking{ false };
};

// The tuning of the throw vector. The plugin window changes it while testing (vr_throwable_tuning).
struct HandMotionSettings {
    // Treat samples the VR runtime reports as not tracked as invalid. Without the runtime's
    // state, or with this off, the travel and speed checks below detect lost tracking.
    bool use_runtime_tracking{ true };
    // VInterpTo speed of the throw vector. _BP_MeleeWeaponHandler uses 6, which lags a throw.
    float interp_speed{ 20.f };
    // How much of the spin lead turns the vector at the release (VRHandSpin): 0 is off, 1 is
    // the full turn for an arm turning stiffly. A wrist flick turns the controller faster than
    // the path, so less than 1.
    float spin_lead{ 0.5f };
    // The largest turn of the vector by the spin lead, in degrees.
    float max_lead_degrees{ 15.f };
    // Valid samples a throw vector needs at the release.
    int min_samples{ 4 };
    // Invalid samples in a row after which tracking counts as lost.
    int lost_after{ 3 };
    // Valid samples before a loss that still give a usable throw vector.
    int min_samples_before_loss{ 3 };
    // A sample further than this from its prediction is a jump, in world units.
    float max_jump{ 20.f };
    // Above this hand speed the turn check runs, in units per second. Slower, the direction is noise.
    float turn_check_speed{ 100.f };
    // A sample whose direction turns more than this from the last valid one is a turn back.
    float max_turn_degrees{ 45.f };
    // A speed drop faster than this is a slowdown, in units per second squared. Lost tracking
    // on WMR stops a swing and moves the controller back towards the body.
    float max_slowdown{ 25000.f };
    // Below this release speed the item drops.
    float still_speed{ 15.f };
    // Without the runtime's state, a throw needs at least this controller travel over the valid
    // samples, in world units.
    float min_travel{ 60.f };
    // Without the runtime's state, a throw needs at least this release speed, in units per
    // second. Between still_speed and this, the release gets the lost tracking toss. A vector
    // kept from before a loss needs it too, with or without the runtime's state.
    float min_throw_speed{ 100.f };
};

// The throw vector of each hand, from the VR body's motion controller components, which UEVR
// moves with the controllers and which hold what the hand holds.
//
// While a throw is built, every engine tick adds one sample of the controller's world location.
// A sample the VR runtime reports as not tracked (ControllerTracking) is invalid. Each other
// sample is checked against the one predicted from the last valid sample: always for a jump,
// and without the runtime's state also for a slowdown or a turn back. A valid sample moves the
// throw vector towards its velocity with VInterpTo, the way _BP_MeleeWeaponHandler builds
// GripVelocityVector. An invalid sample is replaced by the prediction.
//
// lost_after invalid samples in a row mean tracking is lost. The vector built so far is kept
// when it has min_samples_before_loss valid samples, and a new vector starts with the next
// tracked sample. At the release the new vector is used when it is a throw, else the kept one
// when it is at least min_throw_speed.
//
// The velocities are measured in the world, so they include the pawn's own movement. The game
// camera is no reference for this: the mod attaches it to the right hand or to the weapon barrel.
class VRHandMotion final
{
public:
    // Called once per engine tick. Adds a sample to each hand whose throw is being built.
    static void sample(SDK::A_BP_VRBody_C* vr_body, float delta);

    // Starts a new throw vector for the hand, for example when it arms a grenade.
    static void start(VRHand hand);
    // Stops adding samples, for example when the grip opens. The vector stays for throw_motion.
    static void stop(VRHand hand);

    // Forgets both hands' throws, for example after a level change.
    static void reset();

    // The hand's motion controller component, or nullptr without a VR body.
    static SDK::UMotionControllerComponent* controller(SDK::A_BP_VRBody_C* vr_body, VRHand hand);

    // The hand's throw vector, or LostTracking when it was not built from enough valid samples.
    static HandThrowMotion throw_motion(VRHand hand);

    static HandMotionSettings& settings();

private:
    enum class SampleCheck { Valid, Jump, TurnBack, Slowdown, NotTracked };

    // One throw vector and the samples it was built from.
    struct Build {
        bool has_location{ false };
        bool has_velocity{ false };
        // Every sample so far had the runtime's tracking state.
        bool runtime_tracking{ true };
        // The last valid or predicted location.
        SDK::FVector location{};
        // The velocity of the last valid sample, in units per second.
        SDK::FVector velocity{};
        // The throw vector, in units per second.
        SDK::FVector vector{};
        // The orientation of the last valid sample, and the seconds since it.
        ControllerAxes axes{};
        float axes_age{ 0.f };
        // The spin, smoothed like the vector, and the spin of the last valid sample, in radians
        // per second about a world axis.
        SDK::FVector spin{};
        SDK::FVector last_spin{};
        float last_delta{ 0.f };
        int valid_samples{ 0 };
        int invalid_in_row{ 0 };
        float travel{ 0.f };
    };

    struct Throw {
        bool building{ false };
        // A loss ended the last build; the next tracked sample starts a new one.
        bool restarting{ false };
        Build current{};
        // The last build tracking was lost in, when it had enough valid samples to use.
        Build before_loss{};
        bool has_before_loss{ false };
    };

    // What one tick read from the controller.
    struct Reading {
        SDK::FVector location{};
        ControllerAxes axes{};
        ControllerTrackingState tracking{};
        float delta{ 0.f };
    };

    // One new sample and what it is compared with.
    struct Candidate {
        SDK::FVector location{};
        SDK::FVector velocity{};
        SDK::FVector predicted{};
        ControllerAxes axes{};
        ControllerTrackingState tracking{};
        float delta{ 0.f };
    };

    static void sample_hand(SDK::A_BP_VRBody_C* vr_body, VRHand hand, float delta);
    static void add_sample(Throw& hand_throw, VRHand hand, const Reading& reading);
    static void start_build(Throw& hand_throw, VRHand hand, const Reading& reading);
    static SampleCheck check(const Build& build, const Candidate& candidate);
    static HandRelease release_kind(const Build& build, int needed_samples);
    static HandRelease kept_release_kind(const Build& kept);
    static HandThrowMotion motion_of(const Build& build, HandRelease kind, bool before_loss);
    static void accept(Build& build, const Candidate& candidate);
    static void update_spin(Build& build, const Candidate& candidate);
    static void reject(Throw& hand_throw, VRHand hand, const Candidate& candidate, SampleCheck reason);
    static void lose_tracking(Throw& hand_throw, VRHand hand);
    static Throw& hand_throw(VRHand hand);

    static SDK::A_BP_VRBody_C* s_vr_body;
    static Throw s_left;
    static Throw s_right;
    static HandMotionSettings s_settings;
};
