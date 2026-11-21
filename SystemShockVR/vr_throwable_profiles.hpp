#pragma once

#include <span>

#include "SDK/Engine_classes.hpp"

namespace SDK {
class UITEM_WeaponBase_C;
class UITEM_HandheldExplosive_Base_C;
class UITEM_ExplosiveBase_C;
class AExplosiveProjectile_Base_C;
}

// How the launch speed follows the hand speed v. Both are capped by ThrowableProfile::max_speed.
enum class ThrowSpeedMode {
    // speed_scale * v
    Linear,
    // quadratic_a * v^2 + quadratic_b * v: a makes fast throws gain more than slow ones.
    Quadratic,
};

// A projectile the throw has just spawned, for the profile's on_spawned step.
struct SpawnedThrowable {
    // The handheld the player holds, for example WEAPON_FragGrenadeManager.
    SDK::UITEM_HandheldExplosive_Base_C* item{ nullptr };
    // The inventory item the throw took out of the bag, for example ITEM_FragGrenade.
    SDK::UITEM_ExplosiveBase_C* removed_item{ nullptr };
    SDK::AExplosiveProjectile_Base_C* projectile{ nullptr };
    // The launch speed in world units per second.
    float speed{ 0.f };
    // Play times the thrown grenade's fuse continues from: when the item was armed and when its
    // fuse beep last played (InitializeGrenade).
    float armed_time{ 0.f };
    float last_beep_time{ 0.f };
};

// What differs between throwables. VRThrowable runs the same steps for all of them: arm with
// the game's animation, spawn the projectile at the hand, launch it with the hand's velocity.
// A profile says which held item it is for and does what the game's own throw does only for
// that item: the steps of its LaunchExplosiveFromCamera and ThrowExplosive overrides.
// See documentation/grenades.md.
//
// To add a throwable, write its profile in vr_throwable_profiles.cpp and add it to kProfiles.
// Grenades and proximity mines whose physical throw is off have no profile here; the aimed
// throw throws them with the same profile (vr_aimed_throw.hpp).
struct ThrowableProfile {
    // For the log.
    const char* name;

    // True when the held handheld explosive is this throwable, for example its grenade manager.
    bool (*matches)(const SDK::UITEM_HandheldExplosive_Base_C* item);

    // The launch speed from the hand speed, in units per second (see ThrowSpeedMode). The plugin
    // window changes these while testing (vr_throwable_tuning).
    ThrowSpeedMode speed_mode;
    float speed_scale;
    // The quadratic mode's a (seconds per unit) and b (no unit).
    float quadratic_a;
    float quadratic_b;
    // The part of the pawn's own velocity added to the throw, unscaled by speed_mode.
    float pawn_velocity_share;
    // The largest launch speed, with the pawn's part included.
    float max_speed;
    // The smallest launch speed, with the pawn's part included. A slower throw keeps its
    // direction at this speed. A release without any motion stays at 0.
    float min_speed{ 0.f };
    // Degrees added to the pitch of the hand's launch direction; negative throws lower. At the
    // release the hand still moves up along the arc of the swing, so a throw leaves higher than
    // the player aims. Grenades fall enough for this not to matter; the hovering mine does not.
    float launch_pitch_offset{ 0.f };

    // True to spawn the projectile level, with only the hand's yaw, instead of with the hand's
    // rotation. The proximity mine needs it: its hover in flight works only while it is level.
    bool spawn_level{ false };

    // Before the item leaves the hand. The frag grenade stops the fuse beep of the hand here.
    void (*on_released)(SDK::UITEM_HandheldExplosive_Base_C* item);

    // After the spawn, before the launch velocity. The frag grenade starts its fuse and sets
    // its contact damage here.
    void (*on_spawned)(const SpawnedThrowable& spawned);

    // The gravity the predicted path of the aimed throw uses for this launch velocity, in units
    // per second squared (negative is down). nullptr, or a result of 0, means the world's
    // gravity. The proximity mine flies with its own down force instead of gravity.
    float (*path_gravity_z)(const SDK::FVector& velocity){ nullptr };
};

class ThrowableProfiles final
{
public:
    // The profile of the held weapon, or nullptr when it is not a throwable the mod throws.
    static const ThrowableProfile* find(const SDK::UITEM_WeaponBase_C* weapon);

    // Every profile, for tuning.
    static std::span<ThrowableProfile* const> all();

    // The grenade profile, also while the physical grenade throw is off. The aimed throw
    // (vr_aimed_throw.hpp) uses its release and spawn steps.
    static const ThrowableProfile& grenade();

    // The proximity mine profile, also while the physical mine throw is off. The aimed throw
    // uses its release and spawn steps.
    static const ThrowableProfile& proximity_mine();

    // True while grenades use the physical throw (the default). Off, a held grenade has no
    // profile and the aimed throw throws it (vr_aimed_throw.hpp). Set from the plugin window
    // for testing; not saved.
    static bool physical_grenade_throw();
    static void set_physical_grenade_throw(bool on);

    // True while the proximity mine uses the physical throw. Off, a held mine has no profile and
    // the aimed throw throws it. The plugin sets it from proximity_mine_physical_throw at start;
    // the plugin window changes it for testing, and that is not saved.
    static bool physical_mine_throw();
    static void set_physical_mine_throw(bool on);

    // The velocity a projectile of this profile gets at the release: the hand's velocity
    // relative to the pawn at the launch speed for its speed (speed_mode), turned by
    // launch_pitch_offset, plus pawn_velocity_share of the pawn's velocity, between min_speed
    // and max_speed.
    static SDK::FVector launch_velocity(const ThrowableProfile& profile, const SDK::FVector& hand_velocity,
                                        const SDK::FVector& pawn_velocity);

private:
    static SDK::FVector hand_launch_velocity(const ThrowableProfile& profile, const SDK::FVector& hand_velocity);
    static float launch_speed(const ThrowableProfile& profile, float hand_speed);
    static SDK::FVector with_pitch_offset(const SDK::FVector& velocity, float offset_degrees);
};
