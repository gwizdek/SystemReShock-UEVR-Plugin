#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "openxr_locate_hook.hpp"
#include "vr_hand.hpp"

enum class ControllerTrackingState {
    // The runtime's state is not available: no hook, OpenVR, or the hand's space not found yet.
    Unknown,
    Tracked,
    // The runtime still reports a position, but an estimated one: the controller lost tracking.
    NotTracked,
};

// Whether the VR runtime tracks each controller's position, from the location flags of the
// controller's grip space (XR_SPACE_LOCATION_POSITION_TRACKED_BIT) that OpenXRLocateHook
// records. Unknown means the plugin cannot tell.
//
// The hook sees every located space but not which hand it belongs to. A hand's grip space is
// the one whose last position equals UEVR's grip pose for that hand: UEVR copies the position
// of the grip location unchanged.
class ControllerTracking final
{
public:
    // Called once per engine tick, before VRHandMotion::sample. Installs the hook once the
    // OpenXR runtime is ready.
    static void update();

    static ControllerTrackingState state(VRHand hand);

    // "tracked", "not tracked" or "unknown", for the log and the plugin window.
    static const char* state_name(ControllerTrackingState state);

    // For the plugin window: what is hooked, or why the runtime state is not available.
    static const std::string& status();

private:
    enum class Phase { WaitingForRuntime, Hooked, Unavailable };

    struct HandSpace {
        openxr::XrSpace space{ nullptr };
        uint64_t last_sequence{ 0 };
        int ticks_without_update{ 0 };
        ControllerTrackingState state{ ControllerTrackingState::Unknown };
    };

    using Spaces = std::array<LocatedSpace, OpenXRLocateHook::kMaxSpaces>;

    static bool ensure_hook();
    static void set_unavailable(const std::string& reason);
    static void update_hand(VRHand hand, const Spaces& spaces, std::size_t count);
    static openxr::XrSpace matching_space(VRHand hand, const Spaces& spaces, std::size_t count);
    static const LocatedSpace* find(openxr::XrSpace space, const Spaces& spaces, std::size_t count);
    static void set_state(VRHand hand, HandSpace& hand_space, ControllerTrackingState state);
    static HandSpace& hand_space(VRHand hand);

    static Phase s_phase;
    static std::string s_status;
    static HandSpace s_left;
    static HandSpace s_right;
};
