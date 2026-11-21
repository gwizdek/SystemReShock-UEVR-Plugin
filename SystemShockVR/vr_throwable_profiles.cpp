#include "vr_throwable_profiles.hpp"

#include "SDK/Engine_classes.hpp"
#include "SDK/ITEM_HandheldExplosive_Base_classes.hpp"
#include "SDK/WEAPON_GrenadeManager_classes.hpp"
#include "SDK/WEAPON_ProximityMineManager_classes.hpp"
#include "SDK/ITEM_ExplosiveBase_classes.hpp"
#include "SDK/GrenadeProjectile_Base_classes.hpp"
#include "SDK/ProximityMineProjectile_classes.hpp"

#include <algorithm>
#include <cmath>

#include "uevr/API.hpp"
#include "plugin_utils.hpp"

using namespace SDK;
using namespace uevr;

namespace {

bool g_physical_grenade_throw = true;
bool g_physical_mine_throw = true;

// The frag, gas and EMP grenade managers are data-only children of WEAPON_GrenadeManager, so
// all three throw the same way. The proximity mine's manager is not one of them.
bool is_grenade(const UITEM_HandheldExplosive_Base_C* item) {
    return g_physical_grenade_throw && PluginUtils::is_a<UWEAPON_GrenadeManager_C>(item);
}

// With the physical mine throw off, the held mine has no profile here and the aimed throw
// throws it.
bool is_proximity_mine(const UITEM_HandheldExplosive_Base_C* item) {
    return g_physical_mine_throw && PluginUtils::is_a<UWEAPON_ProximityMineManager_C>(item);
}

// WEAPON_GrenadeManager.ThrowExplosive clears the beep timer before the base throw.
void stop_hand_beep(UITEM_HandheldExplosive_Base_C* item) {
    auto* manager = static_cast<UWEAPON_GrenadeManager_C*>(item);
    UKismetSystemLibrary::K2_ClearAndInvalidateTimerHandle(manager, manager->FuseBeepTimerHandle);
}

// WEAPON_GrenadeManager.LaunchExplosiveFromCamera: the grenade keeps the fuse time and the beep
// rhythm of the hand, never detonates on contact, and gets contact damage from the speed. The
// throw passes the hand's fuse times, so the offhand, which has no armed manager, works too.
void initialize_grenade(const SpawnedThrowable& spawned) {
    if (!PluginUtils::is_a<AGrenadeProjectile_Base_C>(spawned.projectile)) {
        API::get()->log_error("[vr_throwable_profiles][initialize_grenade] Projectile is not a grenade");
        return;
    }
    int32 contact_damage = 0;
    spawned.removed_item->GetContactDamageFromSpeed(spawned.speed, &contact_damage);
    static_cast<AGrenadeProjectile_Base_C*>(spawned.projectile)->InitializeGrenade(
        spawned.armed_time, spawned.last_beep_time, false, contact_damage);
    API::get()->log_warn("[vr_throwable_profiles][initialize_grenade] speed=%.0f ContactDamage=%d", spawned.speed, contact_damage);
}

// The vanilla throw is 800 (toss) or 1200 (throw) units per second; max_speed keeps the vanilla
// throw speed. The linear scale 3.0 was tested in the game and reaches 1200 at a hand speed of
// 400. The quadratic mode is slower for slow throws and faster for fast ones: 233 at 100 units
// per second, 897 at 300, and 1200 at about 372.
ThrowableProfile kGrenade{
    .name = "grenade",
    .matches = is_grenade,
    .speed_mode = ThrowSpeedMode::Quadratic,
    .speed_scale = 3.0f,
    .quadratic_a = 0.0033f,
    .quadratic_b = 2.0f,
    .pawn_velocity_share = 0.7f,
    .max_speed = 1200.f,
    .on_released = stop_hand_beep,
    .on_spawned = initialize_grenade,
};

// The proximity mine has no fuse beep in the hand.
void no_release_step(UITEM_HandheldExplosive_Base_C*) {
}

// The spin WEAPON_ProximityMineManager.LaunchExplosiveFromCamera gives the mine, in degrees per
// second around the world's up axis.
constexpr float kMineSpinDegrees = 1080.f;

// WEAPON_ProximityMineManager.LaunchExplosiveFromCamera: InitializeProximityMine turns physics on
// (InitializeExplosive), turns on hit events and the tick that arms the mine when it lands. The
// game then spins the mine; the spin stays when the plugin sets the launch velocity after this.
void initialize_proximity_mine(const SpawnedThrowable& spawned) {
    if (!PluginUtils::is_a<AProximityMineProjectile_C>(spawned.projectile)) {
        API::get()->log_error("[vr_throwable_profiles][initialize_proximity_mine] Projectile is not a proximity mine");
        return;
    }
    auto* mine = static_cast<AProximityMineProjectile_C*>(spawned.projectile);
    mine->InitializeProximityMine();
    UPrimitiveComponent* body = nullptr;
    mine->GetExplosivePhysicsComponent(&body);
    if (body != nullptr) {
        body->SetPhysicsAngularVelocityInDegrees(FVector{ 0.f, 0.f, kMineSpinDegrees }, false,
            UKismetStringLibrary::Conv_StringToName(L"None"));
    }
    API::get()->log_warn("[vr_throwable_profiles][initialize_proximity_mine] speed=%.0f", spawned.speed);
}

// ProximityMineProjectile.UpdateHoverMotion in flight, as a constant gravity for the predicted
// path. Every tick the mine turns gravity off and adds a down force of lerp(980, 200, hover),
// where hover = (horizontal speed / 1500, at most 1)^10 while the mine is level. The force is
// not an acceleration, so the mesh's mass divides it. The 0.01 linear damping slows the mine
// by about 1 % per second, and the 10th power turns that into about 10 % less hover per second,
// so the real mine is pulled down harder the longer it flies. The path takes the hover at the
// speed the mine has about 1 s into the flight.
constexpr float kMineMass = 0.817f;
constexpr float kMineHoverSpeed = 1500.f;
constexpr float kMineDownForce = 980.f;
constexpr float kMineHoverDownForce = 200.f;
constexpr float kMineFlightSpeedScale = 0.99f;

float proximity_mine_path_gravity_z(const FVector& velocity) {
    const double horizontal = std::sqrt(velocity.X * velocity.X + velocity.Y * velocity.Y) * kMineFlightSpeedScale;
    const float speed_factor = std::min(static_cast<float>(horizontal) / kMineHoverSpeed, 1.f);
    const float hover = std::pow(speed_factor, 10.f);
    const float down_force = kMineDownForce + (kMineHoverDownForce - kMineDownForce) * hover;
    return -down_force / kMineMass;
}

// The vanilla mine flies at its ThrowSpeed of 1500. ProximityMineProjectile.UpdateHoverMotion
// turns gravity off and pulls the mine down with less force the closer its horizontal speed is
// to 1500 and the more level it is. min_speed and max_speed are both 1500, so every throw gets
// the vanilla speed and lift and the hand gives only the direction; speed_scale does not count
// then. Throws in the game left on average 25 degrees above the head's pitch (12 to 32), where
// the vanilla mine flies; the pitch offset takes most of that out.
ThrowableProfile kProximityMine{
    .name = "proximity mine",
    .matches = is_proximity_mine,
    .speed_mode = ThrowSpeedMode::Linear,
    .speed_scale = 5.0f,
    .quadratic_a = 0.0033f,
    .quadratic_b = 2.0f,
    .pawn_velocity_share = 0.7f,
    .max_speed = 1500.f,
    .min_speed = 1500.f,
    .launch_pitch_offset = -15.f,
    .spawn_level = true,
    .on_released = no_release_step,
    .on_spawned = initialize_proximity_mine,
    .path_gravity_z = proximity_mine_path_gravity_z,
};

ThrowableProfile* const kProfiles[]{ &kGrenade, &kProximityMine };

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

const ThrowableProfile& ThrowableProfiles::grenade() {
    return kGrenade;
}

const ThrowableProfile& ThrowableProfiles::proximity_mine() {
    return kProximityMine;
}

bool ThrowableProfiles::physical_grenade_throw() {
    return g_physical_grenade_throw;
}

void ThrowableProfiles::set_physical_grenade_throw(bool on) {
    g_physical_grenade_throw = on;
}

bool ThrowableProfiles::physical_mine_throw() {
    return g_physical_mine_throw;
}

void ThrowableProfiles::set_physical_mine_throw(bool on) {
    g_physical_mine_throw = on;
}

FVector ThrowableProfiles::launch_velocity(const ThrowableProfile& profile, const FVector& hand_velocity,
                                           const FVector& pawn_velocity) {
    const FVector velocity = hand_launch_velocity(profile, hand_velocity) + pawn_velocity * profile.pawn_velocity_share;
    const float speed = static_cast<float>(velocity.Magnitude());
    if (speed <= 0.f) {
        return velocity;
    }
    const float clamped = std::clamp(speed, std::min(profile.min_speed, profile.max_speed), profile.max_speed);
    return velocity * (clamped / speed);
}

FVector ThrowableProfiles::hand_launch_velocity(const ThrowableProfile& profile, const FVector& hand_velocity) {
    const float hand_speed = static_cast<float>(hand_velocity.Magnitude());
    if (hand_speed <= 0.f) {
        return {};
    }
    const FVector velocity = hand_velocity * (launch_speed(profile, hand_speed) / hand_speed);
    return with_pitch_offset(velocity, profile.launch_pitch_offset);
}

// Turns the velocity up or down in its vertical plane and keeps its speed. A vertical velocity
// has no such plane and stays as it is.
FVector ThrowableProfiles::with_pitch_offset(const FVector& velocity, float offset_degrees) {
    constexpr double kDegreesToRadians = 3.14159265358979323846 / 180.0;
    constexpr double kMaxPitch = 89.0 * kDegreesToRadians;
    const double horizontal = std::sqrt(velocity.X * velocity.X + velocity.Y * velocity.Y);
    if (offset_degrees == 0.f || horizontal < 1e-3) {
        return velocity;
    }
    const double speed = velocity.Magnitude();
    const double pitch = std::clamp(std::atan2(static_cast<double>(velocity.Z), horizontal) + offset_degrees * kDegreesToRadians,
                                    -kMaxPitch, kMaxPitch);
    const double horizontal_scale = speed * std::cos(pitch) / horizontal;
    return FVector{ static_cast<float>(velocity.X * horizontal_scale), static_cast<float>(velocity.Y * horizontal_scale),
                    static_cast<float>(speed * std::sin(pitch)) };
}

float ThrowableProfiles::launch_speed(const ThrowableProfile& profile, float hand_speed) {
    const float speed = profile.speed_mode == ThrowSpeedMode::Quadratic
        ? (profile.quadratic_a * hand_speed + profile.quadratic_b) * hand_speed
        : profile.speed_scale * hand_speed;
    return std::min(speed, profile.max_speed);
}
