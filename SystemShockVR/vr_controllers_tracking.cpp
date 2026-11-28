// The runtime's tracking state of VRControllers. See vr_controllers.hpp.

#include "vr_controllers.hpp"

#include <cmath>

#include "uevr/API.hpp"
#include "vr_settings.hpp"

using namespace openxr;
using namespace uevr;

VRControllers::HookPhase VRControllers::s_hook_phase{ HookPhase::WaitingForRuntime };
std::string VRControllers::s_tracking_status{ "waiting for the VR runtime" };
VRControllers::HandSpace VRControllers::s_left_space{};
VRControllers::HandSpace VRControllers::s_right_space{};

namespace {

// UEVR's grip pose and the located position are the same floats; this only allows for rounding.
constexpr float kMatchMeters = 0.0001f;
// A hand's space the runtime has not located for this many ticks is forgotten, for example
// after UEVR restarted its OpenXR session with new spaces.
constexpr int kStaleTicks = 90;

bool same_position(const XrVector3f& located, const UEVR_Vector3f& grip) {
    return std::fabs(located.x - grip.x) < kMatchMeters && std::fabs(located.y - grip.y) < kMatchMeters &&
           std::fabs(located.z - grip.z) < kMatchMeters;
}

} // namespace

const char* VRControllers::tracking_name(ControllerTrackingState state) {
    switch (state) {
    case ControllerTrackingState::Tracked: return "tracked";
    case ControllerTrackingState::NotTracked: return "not tracked";
    default: return "unknown";
    }
}

const std::string& VRControllers::tracking_status() {
    return s_tracking_status;
}

void VRControllers::update_tracking() {
    if (!ensure_hook()) {
        return;
    }
    Spaces spaces{};
    const std::size_t count = OpenXRRuntime::snapshot(spaces);
    update_hand_tracking(VRHand::Left, spaces, count);
    update_hand_tracking(VRHand::Right, spaces, count);
}

bool VRControllers::ensure_hook() {
    if (s_hook_phase != HookPhase::WaitingForRuntime) {
        return s_hook_phase == HookPhase::Hooked;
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
    const RuntimeHookResult result = OpenXRRuntime::install(instance);
    if (!result.installed) {
        set_unavailable(result.message);
        return false;
    }
    s_hook_phase = HookPhase::Hooked;
    s_tracking_status = result.message;
    API::get()->log_warn("[vr_controllers][ensure_hook] %s", s_tracking_status.c_str());
    return true;
}

void VRControllers::set_unavailable(const std::string& reason) {
    s_hook_phase = HookPhase::Unavailable;
    s_tracking_status = "not available: " + reason;
    API::get()->log_warn("[vr_controllers][set_unavailable] Runtime tracking state not available: %s", reason.c_str());
}

void VRControllers::update_hand_tracking(VRHand hand, const Spaces& spaces, std::size_t count) {
    HandSpace& current = hand_space(hand);
    if (const XrSpace matched = matching_space(hand, spaces, count)) {
        current.space = matched;
    }
    const LocatedSpace* located = find(current.space, spaces, count);
    if (located == nullptr) {
        set_tracking(hand, ControllerTrackingState::Unknown);
        return;
    }
    if (located->sequence != current.last_sequence) {
        current.last_sequence = located->sequence;
        current.ticks_without_update = 0;
    }
    else if (++current.ticks_without_update > kStaleTicks) {
        current.space = nullptr;
        set_tracking(hand, ControllerTrackingState::Unknown);
        return;
    }
    const bool tracked = (located->flags & kPositionTracked) != 0;
    set_tracking(hand, tracked ? ControllerTrackingState::Tracked : ControllerTrackingState::NotTracked);
}

// Only spaces located against UEVR's stage space with a valid position can be a grip space.
XrSpace VRControllers::matching_space(VRHand hand, const Spaces& spaces, std::size_t count) {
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

const LocatedSpace* VRControllers::find(XrSpace space, const Spaces& spaces, std::size_t count) {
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

// Logged only with [debug] log_controller_tracking on, which tests set: a controller put down or
// out of view changes state often and would fill the log. The plugin window shows the current
// state, and the throw logs it at the release.
void VRControllers::set_tracking(VRHand hand, ControllerTrackingState tracking) {
    ControllerState& current = state(hand);
    if (current.tracking == tracking) {
        return;
    }
    if (VRSettings::log_controller_tracking()) {
        API::get()->log_warn("[vr_controllers][set_tracking] %s hand: %s -> %s",
            hand_name(hand), tracking_name(current.tracking), tracking_name(tracking));
    }
    current.tracking = tracking;
}

VRControllers::HandSpace& VRControllers::hand_space(VRHand hand) {
    return hand == VRHand::Left ? s_left_space : s_right_space;
}
