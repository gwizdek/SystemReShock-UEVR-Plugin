#pragma once

#include <optional>

#include "SDK/Engine_classes.hpp"
#include "vr_controllers.hpp"

namespace SDK {
class APAWN_Hacker_Simple_C;
class A_BP_VRBody_C;
class UITEM_HandheldExplosive_Base_C;
class UITEM_ExplosiveBase_C;
class AExplosiveProjectile_Base_C;
}

struct ThrowableProfile;

// What the throw code needs from the plugin each call.
struct ThrowContext {
    SDK::UWorld* world{ nullptr };
    SDK::APAWN_Hacker_Simple_C* pawn{ nullptr };
    SDK::A_BP_VRBody_C* vr_body{ nullptr };
};

// One release: what is thrown, from which hand, and how fast.
struct ThrowRelease {
    const ThrowableProfile* profile{ nullptr };
    SDK::UITEM_HandheldExplosive_Base_C* item{ nullptr };
    VRHand hand{ VRHand::Right };
    // World units per second.
    SDK::FVector velocity{};
};

// The throw itself, done with the game's own functions in the order of
// ITEM_HandheldExplosive_Base.ThrowExplosive. The plugin spawns the projectile with the item's
// SpawnExplosive, which returns it, at the hand's motion controller instead of at the arms'
// PropRoot socket, and gives it the controller's velocity instead of the camera's direction.
// See documentation/grenades.md.
class VRThrowableLaunch final
{
public:
    // Throws the armed item: takes it out of the inventory, spawns its projectile at the hand
    // and launches it. Returns the projectile, or nullptr when the game spawned none.
    // The caller then calls finish_throw, when the hand may draw the next item.
    static SDK::AExplosiveProjectile_Base_C* throw_item(const ThrowContext& context, const ThrowRelease& release);

    // EVENT_OnThrowFinished: shows the display mesh again and draws the next item, or holsters
    // when none is left. The game's own throw calls it when the throw montage ends.
    static void finish_throw(SDK::UITEM_HandheldExplosive_Base_C* item);

    // Where a projectile thrown from this hand starts: the hand's motion controller, moved out
    // of walls. Empty when the VR body has no controller component.
    static std::optional<SDK::FVector> hand_spawn_location(const ThrowContext& context, VRHand hand);

    // Disarms the armed item in the hand with the game's TryDisarmExplosive. The item stays in
    // the inventory. Returns false when the game did not disarm it.
    static bool disarm(const ThrowContext& context, SDK::UITEM_HandheldExplosive_Base_C* item);

    // The pawn and the VR body, for traces that must not hit the player.
    static const SDK::TArray<SDK::AActor*>& player_actors(const ThrowContext& context);

private:
    static void log_throw(const ThrowContext& context, const ThrowRelease& release, float speed);
    static void prepare_hands(const ThrowContext& context, const ThrowRelease& release);
    static SDK::UITEM_ExplosiveBase_C* take_armed_item(SDK::UITEM_HandheldExplosive_Base_C* item);
    static SDK::AExplosiveProjectile_Base_C* spawn_at_hand(const ThrowContext& context, SDK::UITEM_ExplosiveBase_C* removed,
                                                           const ThrowRelease& release);
    static SDK::FRotator spawn_rotation(const ThrowableProfile& profile, const SDK::USceneComponent& controller);
    static void apply_damage_settings(SDK::UITEM_HandheldExplosive_Base_C* item, SDK::AExplosiveProjectile_Base_C* projectile);
    static SDK::UPrimitiveComponent* physics_component(SDK::AExplosiveProjectile_Base_C* projectile);
    static void set_velocity(SDK::UPrimitiveComponent* body, const ThrowRelease& release);
    static SDK::FVector clear_of_walls(const ThrowContext& context, const SDK::FVector& target);
};
