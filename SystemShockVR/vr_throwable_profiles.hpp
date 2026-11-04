#pragma once

#include <span>

namespace SDK {
class UITEM_WeaponBase_C;
class UITEM_HandheldExplosive_Base_C;
class UITEM_ExplosiveBase_C;
class AExplosiveProjectile_Base_C;
}

// A projectile the throw has just spawned, for the profile's on_spawned step.
struct SpawnedThrowable {
    // The handheld the player holds, for example WEAPON_FragGrenadeManager.
    SDK::UITEM_HandheldExplosive_Base_C* item{ nullptr };
    // The inventory item the throw took out of the bag, for example ITEM_FragGrenade.
    SDK::UITEM_ExplosiveBase_C* removed_item{ nullptr };
    SDK::AExplosiveProjectile_Base_C* projectile{ nullptr };
    // The launch speed in world units per second. Zero for an explosion in the hand.
    float speed{ 0.f };
};

// What differs between throwables. VRThrowable runs the same steps for all of them: arm with
// the game's animation, spawn the projectile at the hand, launch it with the hand's velocity.
// A profile says which held item it is for and does what the game's own throw does only for
// that item: the steps of its LaunchExplosiveFromCamera and ThrowExplosive overrides.
// See documentation/grenades.md.
//
// To add a throwable, write its profile in vr_throwable_profiles.cpp and add it to kProfiles.
// Throwables without a profile keep the vanilla throw.
struct ThrowableProfile {
    // For the log.
    const char* name;

    // True when the held handheld explosive is this throwable, for example its grenade manager.
    bool (*matches)(const SDK::UITEM_HandheldExplosive_Base_C* item);

    // The launch speed from the hand speed v, never above the item's ThrowSpeed:
    //   speed_scale * v                                                 up to gain_start_speed,
    //   speed_scale * (v + speed_gain * (v - gain_start_speed)^2 / gain_start_speed)  above it.
    // Slow throws are linear; faster ones reach ThrowSpeed sooner. The curve has no kink at
    // gain_start_speed. The plugin window changes all three while testing (vr_throwable_tuning).
    float speed_scale;
    float speed_gain;
    // Hand speed in units per second.
    float gain_start_speed;

    // Part of the player's maximum health lost when the fuse runs out in the hand. The blast
    // itself does not hurt the player then.
    float in_hand_health_loss;

    // Before the item leaves the hand. The frag grenade stops the fuse beep of the hand here.
    void (*on_released)(SDK::UITEM_HandheldExplosive_Base_C* item);

    // After the spawn, before the launch velocity. The frag grenade starts its fuse and sets
    // its contact damage here.
    void (*on_spawned)(const SpawnedThrowable& spawned);
};

class ThrowableProfiles final
{
public:
    // The profile of the held weapon, or nullptr when it is not a throwable the mod throws.
    static const ThrowableProfile* find(const SDK::UITEM_WeaponBase_C* weapon);

    // Every profile, for tuning.
    static std::span<ThrowableProfile* const> all();
};
