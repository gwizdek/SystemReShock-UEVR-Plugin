#pragma once

#include "vr_game_context.hpp"

// The gesture that switches the headlamp between the hand and the head (VRHeadlamp::toggle_mode):
// the empty left hand at the backpack, the left grip pressed there and held for kHoldSeconds.
// One quick pulse confirms the switch. A shorter press keeps switching the vision unit on and
// off on its release, as before.
class VRHeadlampModeGesture final
{
public:
    static constexpr float kHoldSeconds = 1.0f;

    // Called with every controller input. grip_down is the left grip's state; at_backpack is true
    // while the empty left hand reaches the backpack. Returns true on the frame the grip is
    // released after the hold switched the mode: the caller then skips the vision unit toggle.
    static bool handle(const GameContext& context, bool grip_down, bool at_backpack);
};
