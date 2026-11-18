#pragma once

#include <optional>

#include "vr_throwable_launch.hpp"

namespace SDK {
class UITEM_HandheldExplosive_Base_C;
class UITEM_ExplosiveBase_C;
}

// The grenade throw while the physical grenade throw is off: the player aims with the hand
// and the grenade leaves the hand along PlayerCamera at the item's ThrowSpeed.
//
// The game's own input runs: the trigger arms the grenade, the release starts the throw
// montage. The game's throw would spawn the grenade at the PropRoot socket of the pawn's arms
// mesh. That mesh hangs on the capsule and plays the flat-screen animation, so the socket is
// to the right of and in front of the body, not at the VR hand.
//
// Like the physical throw, a hot grenade has no countdown in the hand (VRThrowable::keep_hot):
// otherwise the game's fuse throws it after 3 s with no fuse left, and it explodes at once.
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
    // Where the grenade would start and how fast, for the predicted path.
    struct Launch {
        SDK::FVector start{};
        // World units per second.
        SDK::FVector velocity{};
    };

    // Called from the input callback when the right trigger is released, before the game sees
    // the release.
    static void handle_trigger_release(const ThrowContext& context);

    // Called once per engine tick during play.
    static void handle_tick(const ThrowContext& context);

    // Forgets a throw that waits for its montage, for example after a level change.
    static void reset();

    // The launch of the equipped grenade while the aimed throw is on and the grenade is hot
    // (armed). Empty otherwise.
    static std::optional<Launch> hot_grenade_launch(const ThrowContext& context);

private:
    struct HotGrenade {
        SDK::UITEM_HandheldExplosive_Base_C* item{ nullptr };
        SDK::UITEM_ExplosiveBase_C* armed{ nullptr };
        VRHand hand{ VRHand::Right };
    };

    static std::optional<HotGrenade> hot_grenade(const ThrowContext& context);
    static VRHand holding_hand(const ThrowContext& context, const SDK::UITEM_HandheldExplosive_Base_C* item);
    static std::optional<Launch> launch(const ThrowContext& context, const HotGrenade& grenade);
    static bool is_throwing(SDK::UITEM_HandheldExplosive_Base_C* item);
    static void throw_grenade(const ThrowContext& context, const HotGrenade& grenade);
    static void finish_when_montage_ends(const ThrowContext& context);
    static void keep_hot(const ThrowContext& context, const HotGrenade& grenade);

    // The handheld whose throw montage still runs after the plugin threw its grenade.
    static SDK::UITEM_HandheldExplosive_Base_C* s_waiting_item;
    static float s_waiting_since;
    // True once the throw or toss montage ran after the plugin's throw.
    static bool s_montage_seen;
    // The hot handheld whose game fuse the plugin already stopped.
    static SDK::UITEM_HandheldExplosive_Base_C* s_hot_item;
};
