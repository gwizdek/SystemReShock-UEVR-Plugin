#pragma once

#include <optional>

#include "vr_throwable_launch.hpp"

namespace SDK {
class UITEM_WeaponBase_C;
class UITEM_HandheldExplosive_Base_C;
class UITEM_ExplosiveBase_C;
}

// The throw of a grenade or a proximity mine while its physical throw is off: the player aims
// with the hand and the item leaves the hand along PlayerCamera at the item's ThrowSpeed.
// A grenade uses it while "Physical grenade throw" is off in the plugin window, a mine while
// "Physical mine throw" is off. Both use their throwable profile's release and spawn steps
// (vr_throwable_profiles.hpp).
//
// The game's own input runs: the trigger arms the item, the release starts the throw montage.
// The game's throw would spawn the item at the PropRoot socket of the pawn's arms mesh. That
// mesh hangs on the capsule and plays the flat-screen animation, so the socket is to the right
// of and in front of the body, not at the VR hand. A mine spawned there touched the VR body
// mesh and attached itself to it (ProximityMineProjectile.EVENT_OnProximityMineHit ignores only
// the pawn). The plugin's throw spawns at the hand and lets the projectile pass through the VR
// body for a moment (ThrowBodyClearance).
//
// Like the physical throw, a hot item has no countdown in the hand (VRThrowable::keep_hot):
// otherwise the game's fuse throws a grenade after 3 s with no fuse left, and it explodes at
// once.
//
// So the plugin throws from the hand with VRThrowableLaunch when the trigger is released,
// before the game sees the release. That clears the armed item: the game's Deactivate then
// queues only the toss montage, and its notify, which throws only an armed item, does nothing.
// The game's Deactivate only queues the throw montage, and its notify can fire in the same
// engine tick the montage starts, so watching for the montage is too late. It stays as a
// fallback for a throw the release did not start. When the montage ends, the plugin calls
// EVENT_OnThrowFinished, as the game's throw does.
//
// See documentation/grenade-path-visualizer.md.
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

    // Called from the input callback when the right trigger is released, before the game sees
    // the release.
    static void handle_trigger_release(const ThrowContext& context);

    // Called once per engine tick during play.
    static void handle_tick(const ThrowContext& context);

    // Forgets a throw that waits for its montage, for example after a level change.
    static void reset();

    // The launch of the equipped grenade or mine while the aimed throw is on for it and the
    // item is hot (armed). Empty otherwise.
    static std::optional<Launch> hot_launch(const ThrowContext& context);

private:
    struct HotExplosive {
        SDK::UITEM_HandheldExplosive_Base_C* item{ nullptr };
        SDK::UITEM_ExplosiveBase_C* armed{ nullptr };
        const ThrowableProfile* profile{ nullptr };
        VRHand hand{ VRHand::Right };
    };

    static const ThrowableProfile* aimed_profile(const SDK::UITEM_WeaponBase_C* weapon);
    static std::optional<HotExplosive> hot_explosive(const ThrowContext& context);
    static VRHand holding_hand(const ThrowContext& context, const SDK::UITEM_HandheldExplosive_Base_C* item);
    static std::optional<Launch> launch(const ThrowContext& context, const HotExplosive& explosive);
    static bool is_throwing(SDK::UITEM_HandheldExplosive_Base_C* item);
    static void throw_explosive(const ThrowContext& context, const HotExplosive& explosive);
    static void finish_when_montage_ends(const ThrowContext& context);
    static void keep_hot(const ThrowContext& context, const HotExplosive& explosive);

    // The handheld whose throw montage still runs after the plugin threw its item.
    static SDK::UITEM_HandheldExplosive_Base_C* s_waiting_item;
    static float s_waiting_since;
    // True once the throw or toss montage ran after the plugin's throw.
    static bool s_montage_seen;
    // The hot handheld whose game fuse the plugin already stopped.
    static SDK::UITEM_HandheldExplosive_Base_C* s_hot_item;
};
