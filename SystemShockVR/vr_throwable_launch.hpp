#pragma once

#include "SDK/Engine_classes.hpp"
#include "vr_hand_motion.hpp"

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
    // World units per second. Zero for an explosion in the hand.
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
    // The velocity the projectile gets when the hand lets go now: the hand's throw vector at the
    // profile's launch speed for it, never faster than the vanilla throw. Without a usable throw
    // vector, the vanilla toss from the throwing side's hip towards where the player looks.
    static ThrowRelease measure(const ThrowContext& context, const ThrowableProfile& profile,
                                SDK::UITEM_HandheldExplosive_Base_C* item, VRHand hand);

    // Throws the armed item: takes it out of the inventory, spawns its projectile at the hand
    // and launches it. Returns the projectile, or nullptr when the game spawned none.
    static SDK::AExplosiveProjectile_Base_C* throw_item(const ThrowContext& context, const ThrowRelease& release);

    // Sets the projectile off where it is. The blast spares the player, who loses the
    // profile's part of the maximum health instead.
    static void explode(const ThrowContext& context, const ThrowableProfile& profile, SDK::AExplosiveProjectile_Base_C* projectile);

private:
    static void prepare_hands(const ThrowContext& context, const ThrowRelease& release);
    static SDK::UITEM_ExplosiveBase_C* take_armed_item(SDK::UITEM_HandheldExplosive_Base_C* item);
    static SDK::AExplosiveProjectile_Base_C* spawn_at_hand(const ThrowContext& context, SDK::UITEM_ExplosiveBase_C* removed, VRHand hand);
    static void apply_damage_settings(SDK::UITEM_HandheldExplosive_Base_C* item, SDK::AExplosiveProjectile_Base_C* projectile);
    static SDK::UPrimitiveComponent* physics_component(SDK::AExplosiveProjectile_Base_C* projectile);
    static void set_velocity(SDK::UPrimitiveComponent* body, const ThrowRelease& release);
    static SDK::FVector clear_of_walls(const ThrowContext& context, const SDK::FVector& target);
    static SDK::UITEM_ExplosiveBase_C* thrown_item(SDK::UITEM_HandheldExplosive_Base_C* item);
    static SDK::FVector tracked_velocity(const HandThrowMotion& motion, const ThrowableProfile& profile, SDK::UITEM_ExplosiveBase_C* thrown);
    static float launch_speed(const ThrowableProfile& profile, float hand_speed);
    static SDK::FVector lost_tracking_velocity(const ThrowContext& context, VRHand hand, SDK::UITEM_ExplosiveBase_C* thrown);
    static SDK::FVector clamped(const SDK::FVector& vector, float max_length);
    static void take_health(SDK::APAWN_Hacker_Simple_C* pawn, float part_of_max);
};
