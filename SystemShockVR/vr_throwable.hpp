#pragma once

#include "vr_throwable_launch.hpp"

struct ThrowableProfile;

// The grip and trigger of one hand in this input frame.
struct ThrowButtons {
    bool grip_down{ false };
    bool grip_released{ false };
    bool trigger_pressed{ false };
};

// What the plugin's input code must do after VRThrowable has seen the buttons.
struct ThrowInputResult {
    // The hand holds a throwable: the game must not see this trigger, so it never starts its
    // own throw.
    bool mute_trigger{ false };
    // The grip release threw the item or will throw it once armed; the plugin's own grip
    // release actions, such as the holster gesture, must not run.
    bool grip_release_used{ false };
};

// The physical throw for throwables with a profile (vr_throwable_profiles.hpp).
//
// - The trigger arms while the grip is held: the plugin calls the game's primary attack, so
//   the game's arm animation plays and its own TryArmExplosive runs.
// - Releasing the grip takes the hand's velocity at that moment (VRControllers). An armed item
//   is thrown from the hand with it. Released while still arming, it is thrown with it as soon
//   as it is armed.
// - The plugin, not the game, runs the fuse in the hand, from the time the game would have
//   used. When it runs out, the item explodes in the hand. Without a game fuse, as on combat
//   difficulty 0, it never does.
//
// See documentation/grenades.md.
class VRThrowable final
{
public:
    static ThrowInputResult handle_input(const ThrowContext& context, VRHand hand, const ThrowButtons& buttons);

    // Called once per engine tick, after VRControllers::update.
    static void handle_tick(const ThrowContext& context);

    // Forgets every hand's state, for example after a level change.
    static void reset();

private:
    enum class Phase { Idle, Arming, Armed };

    struct HandState {
        Phase phase{ Phase::Idle };
        bool release_pending{ false };
        float arming_started{ 0.f };
        // The hand's velocity when the grip opened, in world units per second.
        SDK::FVector release_velocity{};
        // Play time at which the fuse runs out in the hand, below 0 when it does not run.
        float fuse_deadline{ -1.f };
    };

    struct Held {
        SDK::UITEM_HandheldExplosive_Base_C* item{ nullptr };
        const ThrowableProfile* profile{ nullptr };
    };

    static Held held(const ThrowContext& context, VRHand hand);
    static HandState& state(VRHand hand);
    static float play_time(const ThrowContext& context);
    static void update_hand(const ThrowContext& context, VRHand hand);
    static void start_arming(const ThrowContext& context, VRHand hand);
    static bool use_grip_release(const ThrowContext& context, VRHand hand, const Held& held);
    static void take_over_fuse(const ThrowContext& context, HandState& hand_state, SDK::UITEM_HandheldExplosive_Base_C* item);
    static void throw_from_hand(const ThrowContext& context, VRHand hand, const Held& held, const SDK::FVector& hand_velocity);
    static void explode_in_hand(const ThrowContext& context, VRHand hand, const Held& held);

    static HandState s_left;
    static HandState s_right;
};
