#include "controller_tracking.hpp"

#include <cmath>

#include "uevr/API.hpp"

using namespace openxr;
using namespace uevr;

ControllerTracking::Phase ControllerTracking::s_phase{ Phase::WaitingForRuntime };
std::string ControllerTracking::s_status{ "waiting for the VR runtime" };
ControllerTracking::HandSpace ControllerTracking::s_left{};
ControllerTracking::HandSpace ControllerTracking::s_right{};

namespace {

// UEVR's grip pose and the located position are the same floats; this only allows for rounding.
constexpr float kMatchMeters = 0.0001f;
// A hand's space the runtime has not located for this many ticks is forgotten, for example
// after UEVR restarted its OpenXR session with new spaces.
constexpr int kStaleTicks = 90;

const char* hand_name(VRHand hand) {
    return hand == VRHand::Left ? "left" : "right";
}

bool same_position(const XrVector3f& located, const UEVR_Vector3f& grip) {
    return std::fabs(located.x - grip.x) < kMatchMeters && std::fabs(located.y - grip.y) < kMatchMeters &&
           std::fabs(located.z - grip.z) < kMatchMeters;
}

} // namespace

void ControllerTracking::update() {
    if (!ensure_hook()) {
        return;
    }
    Spaces spaces{};
    const std::size_t count = OpenXRLocateHook::snapshot(spaces);
    update_hand(VRHand::Left, spaces, count);
    update_hand(VRHand::Right, spaces, count);
}

ControllerTrackingState ControllerTracking::state(VRHand hand) {
    return hand_space(hand).state;
}

const char* ControllerTracking::state_name(ControllerTrackingState state) {
    switch (state) {
    case ControllerTrackingState::Tracked: return "tracked";
    case ControllerTrackingState::NotTracked: return "not tracked";
    default: return "unknown";
    }
}

const std::string& ControllerTracking::status() {
    return s_status;
}

bool ControllerTracking::ensure_hook() {
    if (s_phase != Phase::WaitingForRuntime) {
        return s_phase == Phase::Hooked;
    }
    const UEVR_VRData* vr = API::get()->param()->vr;
    if (!vr->is_runtime_ready()) {
        return false;
    }
    if (!vr->is_openxr()) {
        set_unavailable("the OpenVR runtime is not supported yet");
        return false;
    }
    const auto instance = reinterpret_cast<XrInstance>(API::get()->param()->openxr->get_xr_instance());
    const LocateHookResult result = OpenXRLocateHook::install(instance);
    if (!result.installed) {
        set_unavailable(result.message);
        return false;
    }
    s_phase = Phase::Hooked;
    s_status = result.message;
    API::get()->log_warn("[controller_tracking][ensure_hook] %s", s_status.c_str());
    return true;
}

void ControllerTracking::set_unavailable(const std::string& reason) {
    s_phase = Phase::Unavailable;
    s_status = "not available: " + reason;
    API::get()->log_warn("[controller_tracking][set_unavailable] Runtime tracking state not available: %s. "
        "The throw uses its travel and speed checks instead.", reason.c_str());
}

void ControllerTracking::update_hand(VRHand hand, const Spaces& spaces, std::size_t count) {
    HandSpace& current = hand_space(hand);
    if (const XrSpace matched = matching_space(hand, spaces, count)) {
        current.space = matched;
    }
    const LocatedSpace* located = find(current.space, spaces, count);
    if (located == nullptr) {
        set_state(hand, current, ControllerTrackingState::Unknown);
        return;
    }
    if (located->sequence != current.last_sequence) {
        current.last_sequence = located->sequence;
        current.ticks_without_update = 0;
    }
    else if (++current.ticks_without_update > kStaleTicks) {
        current.space = nullptr;
        set_state(hand, current, ControllerTrackingState::Unknown);
        return;
    }
    const bool tracked = (located->flags & kPositionTracked) != 0;
    set_state(hand, current, tracked ? ControllerTrackingState::Tracked : ControllerTrackingState::NotTracked);
}

// Only spaces located against UEVR's stage space with a valid position can be a grip space.
XrSpace ControllerTracking::matching_space(VRHand hand, const Spaces& spaces, std::size_t count) {
    const UEVR_VRData* vr = API::get()->param()->vr;
    const auto index = hand == VRHand::Left ? vr->get_left_controller_index() : vr->get_right_controller_index();
    UEVR_Vector3f grip{};
    UEVR_Quaternionf rotation{};
    vr->get_grip_pose(index, &grip, &rotation);
    const auto stage = reinterpret_cast<XrSpace>(API::get()->param()->openxr->get_stage_space());
    for (std::size_t i = 0; i < count; ++i) {
        const LocatedSpace& located = spaces[i];
        if (located.base_space != stage || (located.flags & kPositionValid) == 0) {
            continue;
        }
        if (same_position(located.position, grip) || same_position(located.previous_position, grip)) {
            return located.space;
        }
    }
    return nullptr;
}

const LocatedSpace* ControllerTracking::find(XrSpace space, const Spaces& spaces, std::size_t count) {
    if (space == nullptr) {
        return nullptr;
    }
    for (std::size_t i = 0; i < count; ++i) {
        if (spaces[i].space == space) {
            return &spaces[i];
        }
    }
    return nullptr;
}

// Logs each change, so the log shows when the runtime loses and finds a controller.
void ControllerTracking::set_state(VRHand hand, HandSpace& current, ControllerTrackingState state) {
    if (current.state == state) {
        return;
    }
    API::get()->log_warn("[controller_tracking][set_state] %s hand: %s -> %s",
        hand_name(hand), state_name(current.state), state_name(state));
    current.state = state;
}

ControllerTracking::HandSpace& ControllerTracking::hand_space(VRHand hand) {
    return hand == VRHand::Left ? s_left : s_right;
}
