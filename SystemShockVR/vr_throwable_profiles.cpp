#include "vr_throwable_profiles.hpp"

#include "SDK/Engine_classes.hpp"
#include "SDK/ITEM_HandheldExplosive_Base_classes.hpp"
#include "SDK/WEAPON_GrenadeManager_classes.hpp"
#include "SDK/WEAPON_FragGrenadeManager_classes.hpp"
#include "SDK/ITEM_ExplosiveBase_classes.hpp"
#include "SDK/GrenadeProjectile_Base_classes.hpp"

#include <algorithm>

#include "uevr/API.hpp"
#include "plugin_utils.hpp"

using namespace SDK;
using namespace uevr;

namespace {

bool is_frag_grenade(const UITEM_HandheldExplosive_Base_C* item) {
    return PluginUtils::is_a<UWEAPON_FragGrenadeManager_C>(item);
}

// WEAPON_GrenadeManager.ThrowExplosive clears the beep timer before the base throw.
void stop_hand_beep(UITEM_HandheldExplosive_Base_C* item) {
    auto* manager = static_cast<UWEAPON_GrenadeManager_C*>(item);
    UKismetSystemLibrary::K2_ClearAndInvalidateTimerHandle(manager, manager->FuseBeepTimerHandle);
}

// WEAPON_GrenadeManager.LaunchExplosiveFromCamera: the grenade keeps the fuse time and the beep
// rhythm of the hand, never detonates on contact, and gets contact damage from the speed.
void initialize_grenade(const SpawnedThrowable& spawned) {
    if (!PluginUtils::is_a<AGrenadeProjectile_Base_C>(spawned.projectile)) {
        API::get()->log_error("[vr_throwable_profiles][initialize_grenade] Projectile is not a grenade");
        return;
    }
    auto* manager = static_cast<UWEAPON_GrenadeManager_C*>(spawned.item);
    int32 contact_damage = 0;
    spawned.removed_item->GetContactDamageFromSpeed(spawned.speed, &contact_damage);
    static_cast<AGrenadeProjectile_Base_C*>(spawned.projectile)->InitializeGrenade(
        manager->ArmTimestamp, manager->LastFuseBeepTimestamp, false, contact_damage);
    API::get()->log_warn("[vr_throwable_profiles][initialize_grenade] speed=%.0f ContactDamage=%d", spawned.speed, contact_damage);
}

// The vanilla throw is 800 (toss) or 1200 (throw) units per second; max_speed keeps the vanilla
// throw speed. The linear scale 3.0 was tested in the game and reaches 1200 at a hand speed of
// 400. The quadratic mode is slower for slow throws and faster for fast ones: 233 at 100 units
// per second, 897 at 300, and 1200 at about 372.
ThrowableProfile kFragGrenade{
    .name = "frag grenade",
    .matches = is_frag_grenade,
    .speed_mode = ThrowSpeedMode::Quadratic,
    .speed_scale = 3.0f,
    .quadratic_a = 0.0033f,
    .quadratic_b = 2.0f,
    .pawn_velocity_share = 0.7f,
    .max_speed = 1200.f,
    .on_released = stop_hand_beep,
    .on_spawned = initialize_grenade,
};

ThrowableProfile* const kProfiles[]{ &kFragGrenade };

} // namespace

const ThrowableProfile* ThrowableProfiles::find(const UITEM_WeaponBase_C* weapon) {
    if (!PluginUtils::is_a<UITEM_HandheldExplosive_Base_C>(weapon)) {
        return nullptr;
    }
    const auto* item = static_cast<const UITEM_HandheldExplosive_Base_C*>(weapon);
    for (const ThrowableProfile* profile : kProfiles) {
        if (profile->matches(item)) {
            return profile;
        }
    }
    return nullptr;
}

std::span<ThrowableProfile* const> ThrowableProfiles::all() {
    return kProfiles;
}

FVector ThrowableProfiles::launch_velocity(const ThrowableProfile& profile, const FVector& hand_velocity,
                                           const FVector& pawn_velocity) {
    const FVector velocity = hand_launch_velocity(profile, hand_velocity) + pawn_velocity * profile.pawn_velocity_share;
    const float speed = static_cast<float>(velocity.Magnitude());
    return speed > profile.max_speed ? velocity * (profile.max_speed / speed) : velocity;
}

FVector ThrowableProfiles::hand_launch_velocity(const ThrowableProfile& profile, const FVector& hand_velocity) {
    const float hand_speed = static_cast<float>(hand_velocity.Magnitude());
    if (hand_speed <= 0.f) {
        return {};
    }
    return hand_velocity * (launch_speed(profile, hand_speed) / hand_speed);
}

float ThrowableProfiles::launch_speed(const ThrowableProfile& profile, float hand_speed) {
    const float speed = profile.speed_mode == ThrowSpeedMode::Quadratic
        ? (profile.quadratic_a * hand_speed + profile.quadratic_b) * hand_speed
        : profile.speed_scale * hand_speed;
    return std::min(speed, profile.max_speed);
}
