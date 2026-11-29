#include "vr_headlamp_mode_gesture.hpp"

#include <chrono>

#include "vr_controllers.hpp"
#include "vr_headlamp.hpp"

namespace {

using Clock = std::chrono::steady_clock;

// One press of the left grip.
struct GripHold {
    bool down{ false };
    // The press started at the backpack and the hand has stayed there.
    bool counting{ false };
    // The hold switched the mode.
    bool done{ false };
    Clock::time_point start{};
};

GripHold g_hold{};

float seconds_since(Clock::time_point start) {
    return std::chrono::duration<float>(Clock::now() - start).count();
}

} // namespace

bool VRHeadlampModeGesture::handle(const GameContext& context, bool grip_down, bool at_backpack) {
    if (!grip_down) {
        const bool switched = g_hold.done;
        g_hold = {};
        return switched;
    }
    if (!g_hold.down) {
        g_hold = { .down = true, .counting = at_backpack, .start = Clock::now() };
        return false;
    }
    if (!g_hold.counting || g_hold.done) {
        return false;
    }
    if (!at_backpack) {
        g_hold.counting = false;
        return false;
    }
    if (seconds_since(g_hold.start) >= kHoldSeconds) {
        g_hold.done = true;
        VRHeadlamp::toggle_mode(context);
        VRControllers::haptic_pulse(VRHand::Left, 0.08f, 0.7f);
    }
    return false;
}
