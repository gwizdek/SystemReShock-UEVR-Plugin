#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "SDK/Engine_classes.hpp"
#include "openxr_runtime.hpp"

namespace SDK {
class AActor;
class A_BP_VRBody_C;
class UMotionControllerComponent;
}

enum class VRHand { Left, Right };

enum class ControllerTrackingState {
    // The runtime's state is not available: no hook, OpenVR, or the hand's space not found yet.
    Unknown,
    Tracked,
    // The runtime still reports a position, but an estimated one: the controller lost tracking.
    NotTracked,
};

// A controller's orientation, as its three world axes.
struct ControllerAxes {
    SDK::FVector forward{};
    SDK::FVector right{};
    SDK::FVector up{};
};

// Optional smoothing of ControllerState::velocity. The plugin window changes it while testing.
struct VelocitySmoothing {
    bool enabled{ true };
    // Ticks averaged, VRControllers::kMinSmoothingTicks to kMaxSmoothingTicks.
    int ticks{ 3 };
    // Only the direction is smoothed; the speed is the newest tick's. In a throw the hand speeds
    // up until the release, so an average of the speeds lags behind.
    bool speed_from_last_tick{ true };
};

// Slowed drops of the hand's speed after a peak (ControllerState::held_relative_velocity). A
// throw released late, when the hand already slows down, should keep the speed of the swing, as
// a thrown object would. The plugin window changes it while testing.
struct SpeedHold {
    bool enabled{ true };
    // Seconds after a peak in which the speed drops only a little: 10 % of the way at the end.
    float hold_seconds{ 0.2f };
    // How sharply the drop follows after hold_seconds; higher is sharper.
    float steepness{ 8.f };
};

// One controller in the current engine tick.
struct ControllerState {
    // False until the controller has been read once, for example right after a level change.
    bool valid{ false };
    // World location and axes of the hand's motion controller component on the VR body.
    SDK::FVector location{};
    ControllerAxes axes{};
    // The move since the tick before, in world units per second. Zero until two reads.
    SDK::FVector raw_velocity{};
    // raw_velocity, or with smoothing on the average over the last ticks (VelocitySmoothing).
    SDK::FVector velocity{};
    // raw_velocity minus the pawn's move in the same tick: the hand's own motion, without
    // walking, lifts or pushes. Turns of the view (snap and smooth turn) still show in it.
    SDK::FVector raw_relative_velocity{};
    // raw_relative_velocity, smoothed like velocity.
    SDK::FVector relative_velocity{};
    // relative_velocity at the held speed (SpeedHold): the speed rises with the newest tick at
    // once, drops little for hold_seconds after a peak, then follows the newest tick.
    SDK::FVector held_relative_velocity{};
    // The turn since the tick before, in radians per second about a world axis. Zero until two reads.
    SDK::FVector angular_velocity{};
    ControllerTrackingState tracking{ ControllerTrackingState::Unknown };
};

// The state of both VR controllers, read once per engine tick, for any feature that needs it.
//
// Location, axes and the velocities come from the VR body's motion controller components, which
// UEVR moves with the controllers and which hold what the hand holds. They are measured in the
// world, so they include the pawn's own movement. The game camera is no reference for this: the
// mod attaches it to the right hand or to the weapon barrel.
//
// The tracking state comes from the VR runtime (OpenXRRuntime): the location flags of the
// controller's grip space (XR_SPACE_LOCATION_POSITION_TRACKED_BIT). The hook sees every located
// space but not which hand it belongs to. A hand's grip space is the one whose last position
// equals UEVR's grip pose for that hand: UEVR copies the position of the grip location unchanged.
class VRControllers final
{
public:
    static constexpr int kMinSmoothingTicks = 2;
    static constexpr int kMaxSmoothingTicks = 4;

    // Called once per engine tick. Installs the runtime hook once the OpenXR runtime is ready.
    // Without a pawn the relative velocities equal the world ones.
    static void update(SDK::A_BP_VRBody_C* vr_body, SDK::AActor* pawn, float delta);

    // Forgets both controllers' motion, for example after a level change.
    static void reset();

    static const ControllerState& get(VRHand hand);

    // The hand's motion controller component, or nullptr without a VR body.
    static SDK::UMotionControllerComponent* component(SDK::A_BP_VRBody_C* vr_body, VRHand hand);

    // "left" or "right", for the log.
    static const char* hand_name(VRHand hand);
    // One vibration of the hand's controller, amplitude 0 to 1.
    static void haptic_pulse(VRHand hand, float duration, float amplitude);
    // "tracked", "not tracked" or "unknown", for the log and the plugin window.
    static const char* tracking_name(ControllerTrackingState state);
    // For the plugin window: what is hooked, or why the runtime's tracking state is not available.
    static const std::string& tracking_status();

    static VelocitySmoothing& smoothing();
    static SpeedHold& speed_hold();

private:
    enum class HookPhase { WaitingForRuntime, Hooked, Unavailable };

    // What the runtime hook knows about one hand's grip space.
    struct HandSpace {
        openxr::XrSpace space{ nullptr };
        uint64_t last_sequence{ 0 };
        int ticks_without_update{ 0 };
    };

    using Spaces = std::array<LocatedSpace, OpenXRRuntime::kMaxSpaces>;

    // One tick's raw velocities, and whether the runtime tracked the controller in that tick.
    struct VelocitySample {
        SDK::FVector world{};
        SDK::FVector relative{};
        bool tracked{ false };
    };

    // The last kMaxSmoothingTicks samples of one hand, newest at next - 1.
    struct VelocityHistory {
        std::array<VelocitySample, kMaxSmoothingTicks> samples{};
        int next{ 0 };
        int count{ 0 };
        // SpeedHold: the last peak of the relative speed, and the seconds since it.
        float peak_speed{ 0.f };
        float since_peak{ 0.f };
    };

    // vr_controllers.cpp: motion.
    static SDK::FVector pawn_move_velocity(SDK::AActor* pawn, float delta);
    static void read_motion(SDK::A_BP_VRBody_C* vr_body, VRHand hand, float delta, const SDK::FVector& pawn_velocity);
    static void record(VelocityHistory& history, const VelocitySample& sample);
    static void apply_smoothing(ControllerState& current, const VelocityHistory& history);
    static SDK::FVector smoothed(const VelocityHistory& history, SDK::FVector VelocitySample::* field, const SDK::FVector& raw);
    static SDK::FVector with_length(const SDK::FVector& direction, float length, const SDK::FVector& fallback);
    static void update_held_velocity(ControllerState& current, VelocityHistory& history, float delta);
    static float hold_weight(float since_peak);
    static SDK::FVector smoothed_velocity(const VelocityHistory& history, int ticks,
                                          SDK::FVector VelocitySample::* field, const SDK::FVector& raw);
    static ControllerState& state(VRHand hand);
    static VelocityHistory& history(VRHand hand);

    // vr_controllers_tracking.cpp: the runtime's tracking state.
    static void update_tracking();
    static bool ensure_hook();
    static void set_unavailable(const std::string& reason);
    static void update_hand_tracking(VRHand hand, const Spaces& spaces, std::size_t count);
    static openxr::XrSpace matching_space(VRHand hand, const Spaces& spaces, std::size_t count);
    static const LocatedSpace* find(openxr::XrSpace space, const Spaces& spaces, std::size_t count);
    static void set_tracking(VRHand hand, ControllerTrackingState tracking);
    static HandSpace& hand_space(VRHand hand);

    static SDK::A_BP_VRBody_C* s_vr_body;
    static SDK::AActor* s_pawn;
    static bool s_has_pawn_location;
    static SDK::FVector s_pawn_location;
    static ControllerState s_left;
    static ControllerState s_right;
    static VelocityHistory s_left_history;
    static VelocityHistory s_right_history;
    static VelocitySmoothing s_smoothing;
    static SpeedHold s_speed_hold;
    static HookPhase s_hook_phase;
    static std::string s_tracking_status;
    static HandSpace s_left_space;
    static HandSpace s_right_space;
};
