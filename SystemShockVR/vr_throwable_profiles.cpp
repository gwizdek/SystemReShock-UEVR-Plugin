#include "vr_throwable_profiles.hpp"

#include "SDK/Engine_classes.hpp"
#include "SDK/ITEM_HandheldExplosive_Base_classes.hpp"
#include "SDK/WEAPON_GrenadeManager_classes.hpp"
#include "SDK/WEAPON_FragGrenadeManager_classes.hpp"
#include "SDK/ITEM_ExplosiveBase_classes.hpp"
#include "SDK/GrenadeProjectile_Base_classes.hpp"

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

// The vanilla throw is 800 (toss) or 1200 (throw) units per second. Slow throws up to 150 units
// per second keep the linear scale 3.0 tested in the game; with a gain of 2, a hand at about 255
// units per second reaches 1200, where the linear scale needed 400.
ThrowableProfile kFragGrenade{
    .name = "frag grenade",
    .matches = is_frag_grenade,
    .speed_scale = 3.0f,
    .speed_gain = 2.0f,
    .gain_start_speed = 150.f,
    .in_hand_health_loss = 0.25f,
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
