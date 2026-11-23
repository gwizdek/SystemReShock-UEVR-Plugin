#pragma once

#include <optional>

#include "vr_throwable_launch.hpp"

namespace SDK {
class UITEM_WeaponBase_C;
class UITEM_HandheldExplosive_Base_C;
class UITEM_ExplosiveBase_C;
}

// The throw of a grenade or a proximity mine while its physical throw is off, in either hand:
// the player aims with the hand and the item leaves the hand along the hand's motion controller
// at the item's ThrowSpeed. A grenade uses it while "Physical grenade throw" is off in the
// plugin window, a mine while "Physical mine throw" is off. Both use their throwable profile's
// release and spawn steps (vr_throwable_profiles.hpp).
//
// No throw reads PlayerCamera: it is the gun's aim, attached to the barrel of an equipped
// ranged weapon, so the offhand would throw where the gun points. For the main hand with a
// grenade the hand's controller gives the same direction as before, because PlayerCamera is
// then attached to MotionControllerRight.
//
// A hand holds one of two kinds of hot item:
//
// - Equipped (the main hand): the game's own input runs. The trigger arms the item, the release
//   starts the throw montage. The game's throw would spawn the item at the PropRoot socket of
//   the pawn's arms mesh. That mesh hangs on the capsule and plays the flat-screen animation, so
//   the socket is to the right of and in front of the body, not at the VR hand. A mine spawned
//   there touched the VR body mesh and attached itself to it
//   (ProximityMineProjectile.EVENT_OnProximityMineHit ignores only the pawn). So the plugin
//   throws from the hand with VRThrowableLaunch when the trigger is released, before the game
//   sees the release. That clears the armed item: the game's Deactivate then queues only the
//   toss montage, and its notify, which throws only an armed item, does nothing. The notify can
//   fire in the same engine tick the montage starts, so watching for the montage is too late; it
//   stays as a fallback for a throw the release did not start. When the montage ends, the plugin
//   calls EVENT_OnThrowFinished, as the game's throw does. Like the physical throw, a hot item
//   has no countdown in the hand (VRThrowable::keep_hot): otherwise the game's fuse throws a
//   grenade after 3 s with no fuse left, and it explodes at once.
// - Handler (the offhand's explosive from the body slot, VROffhandExplosive): the game never
//   sees it. The trigger press arms it through the hand's explosives handler, the release throws
//   it with VROffhandExplosive::throw_item, which also empties the hand.
//
// See documentation/explosives.md, "The aimed throw" and "The predicted path".
class VRAimedThrow final
{
public:
    // Where the item would start and how it would fly, for the predicted path.
    struct Launch {
        SDK::FVector start{};
        // World units per second.
        SDK::FVector velocity{};
        // The gravity of the path in units per second squared; 0 is the world's gravity
        // (ThrowableProfile::path_gravity_z).
        float gravity_z{ 0.f };
    };

    // Called from the input callback with the hand's trigger, before the game sees it. A press
    // arms the explosive the hand's explosives handler holds; a release throws the hand's hot
    // explosive.
    static void handle_trigger(const ThrowContext& context, VRHand hand, bool pressed, bool released);

    // Called once per engine tick during play.
    static void handle_tick(const ThrowContext& context);

    // Forgets a throw that waits for its montage, for example after a level change.
    static void reset();

    // The launch of the hand's grenade or mine while the aimed throw is on for it and the item
    // is hot (armed). Empty otherwise.
    static std::optional<Launch> hot_launch(const ThrowContext& context, VRHand hand);

private:
    struct HotExplosive {
        SDK::UITEM_HandheldExplosive_Base_C* item{ nullptr };
        // The inventory item the throw would take out of the bag; it gives ThrowSpeed.
        SDK::UITEM_ExplosiveBase_C* armed{ nullptr };
        const ThrowableProfile* profile{ nullptr };
        VRHand hand{ VRHand::Right };
        bool from_handler{ false };
    };

    static const ThrowableProfile* aimed_profile(const SDK::UITEM_WeaponBase_C* weapon);
    static std::optional<HotExplosive> hot_explosive(const ThrowContext& context, VRHand hand);
    static std::optional<HotExplosive> hot_handler_explosive(const ThrowContext& context, VRHand hand);
    static std::optional<HotExplosive> hot_equipped_explosive(const ThrowContext& context);
    static VRHand holding_hand(const ThrowContext& context, const SDK::UITEM_HandheldExplosive_Base_C* item);
    static void arm_handler_explosive(const ThrowContext& context, VRHand hand);
    static std::optional<Launch> launch(const ThrowContext& context, const HotExplosive& explosive);
    static bool is_throwing(SDK::UITEM_HandheldExplosive_Base_C* item);
    static void throw_explosive(const ThrowContext& context, const HotExplosive& explosive);
    static void finish_when_montage_ends(const ThrowContext& context);
    static void keep_hot(const ThrowContext& context, const HotExplosive& explosive);

    // The equipped handheld whose throw montage still runs after the plugin threw its item.
    static SDK::UITEM_HandheldExplosive_Base_C* s_waiting_item;
    static float s_waiting_since;
    // True once the throw or toss montage ran after the plugin's throw.
    static bool s_montage_seen;
    // The hot equipped handheld whose game fuse the plugin already stopped.
    static SDK::UITEM_HandheldExplosive_Base_C* s_hot_item;
};
