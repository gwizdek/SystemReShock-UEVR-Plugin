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

// The physical throw for throwables with a profile (vr_throwable_profiles.hpp), in either hand.
// A hand holds one of two kinds of item:
//
// - Equipped: the game's equipped handheld, which the game puts in the main hand. The trigger
//   arms it while the grip is held: the plugin calls the game's primary attack, so the game's
//   arm animation plays and its own TryArmExplosive runs. An armed item is hot but has no
//   countdown in the hand: the plugin stops the game's fuse and moves ArmTimestamp to the
//   current time every tick, so the fuse beep keeps its slowest rhythm.
// - Handler: the explosive the hand's explosives handler holds, the offhand's from the body
//   slot (VROffhandExplosive). The trigger arms it through the handler at once; the game's
//   handheld is never touched.
//
// For both:
// - The item stays in the hand when the grip opens. An unarmed item goes back only with a grip
//   release in the backpack zone over the shoulders: the main hand's holster gesture, and for the
//   handler's item the hand interaction's TryRelease (the handler's TryReturnToBackpack).
// - A second trigger press disarms it. The handler's item is disarmed at once. The equipped
//   item plays the game's arm animation again and is disarmed when it ends; the game has no
//   disarm animation. A grip release meanwhile does nothing more.
// - Releasing the grip takes the hand's velocity relative to the pawn and the pawn's velocity
//   at that moment (VRControllers). An armed item is thrown from the hand with them and gets its
//   full fuse from the throw. Released while still arming, it is thrown as soon as it is armed.
// - Tracking is checked only at the release. When the VR runtime does not track the hand then,
//   its pose is an estimate: the item is disarmed instead and stays in the hand. Losing tracking
//   while holding does nothing, so tracking can come back before the throw.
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

    // An armed item has no countdown in the hand: stop_game_fuse clears the game's fuse timer
    // once, and keep_hot moves ArmTimestamp to now every tick, so the fuse beep stays slow and
    // the thrown projectile gets its full DetonationTimer. The aimed throw uses them too.
    static void stop_game_fuse(SDK::UITEM_HandheldExplosive_Base_C* item);
    static void keep_hot(const ThrowContext& context, SDK::UITEM_HandheldExplosive_Base_C* item);

private:
    enum class Phase { Idle, Arming, Armed, Disarming };

    // The motion when the grip opened, in world units per second.
    struct ReleaseMotion {
        // The hand relative to the pawn (ControllerState::held_relative_velocity).
        SDK::FVector hand_velocity{};
        SDK::FVector pawn_velocity{};
        // False when the runtime reported the hand as not tracked. Unknown counts as tracked:
        // without the runtime's state the throw still works.
        bool tracked{ true };
    };

    struct HandState {
        Phase phase{ Phase::Idle };
        bool release_pending{ false };
        float arming_started{ 0.f };
        ReleaseMotion release{};
    };

    // Where the hand's item comes from (see the class comment).
    enum class Source { Equipped, Handler };

    struct Held {
        SDK::UITEM_HandheldExplosive_Base_C* item{ nullptr };
        const ThrowableProfile* profile{ nullptr };
        Source source{ Source::Equipped };
    };

    static void sync_body_flags(const ThrowContext& context);
    static Held held(const ThrowContext& context, VRHand hand);
    static HandState& state(VRHand hand);
    static float play_time(const ThrowContext& context);
    static void update_hand(const ThrowContext& context, VRHand hand);
    static void update_equipped(const ThrowContext& context, VRHand hand, const Held& held);
    static void use_trigger(const ThrowContext& context, VRHand hand, const ThrowButtons& buttons, const Held& held);
    static void start_arming(const ThrowContext& context, VRHand hand, const Held& held);
    static void disarm(const ThrowContext& context, VRHand hand, const Held& held);
    static void update_disarming(const ThrowContext& context, VRHand hand, const Held& held, bool armed);
    static bool is_arm_animation_running(const ThrowContext& context, SDK::UITEM_HandheldExplosive_Base_C* item);
    static void finish_disarm(const ThrowContext& context, VRHand hand, const Held& held);
    static bool use_grip_release(const ThrowContext& context, VRHand hand, const Held& held);
    static ReleaseMotion release_motion(const ThrowContext& context, VRHand hand);
    static void finish_release(const ThrowContext& context, VRHand hand, const Held& held, const ReleaseMotion& motion);
    static void throw_from_hand(const ThrowContext& context, VRHand hand, const Held& held, const ReleaseMotion& motion);

    static HandState s_left;
    static HandState s_right;
};
