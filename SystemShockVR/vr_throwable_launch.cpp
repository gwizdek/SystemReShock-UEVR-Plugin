#include "vr_throwable_launch.hpp"

#include "SDK/PAWN_Hacker_Simple_classes.hpp"
#include "SDK/COMP_HackerInventory_classes.hpp"
#include "SDK/COMP_AttribManager_classes.hpp"
#include "SDK/AttributeSystem_classes.hpp"
#include "SDK/CH_Hacker_AnimBP_classes.hpp"
#include "SDK/ITEM_HandheldExplosive_Base_classes.hpp"
#include "SDK/ITEM_ExplosiveBase_classes.hpp"
#include "SDK/InventoryBag_classes.hpp"
#include "SDK/InventoryFunctionLibrary_classes.hpp"
#include "SDK/STRUCT_WeaponMode_structs.hpp"
#include "SDK/ENUM_WeaponProperty_structs.hpp"
#include "SDK/ExplosiveProjectile_Base_classes.hpp"
#include "SDK/ExplosiveProjectile_Base_parameters.hpp"
#include "SDK/HeadMountedDisplay_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"

#include <algorithm>
#include <cmath>

#include "uevr/API.hpp"
#include "plugin_utils.hpp"
#include "virtual_call.hpp"
#include "vr_throwable_profiles.hpp"
#include "vr_throwable_body_clearance.hpp"

using namespace SDK;
using namespace uevr;

namespace {

// After lost tracking the item flies from the throwing side's hip towards the point this far
// along the view, raised by kLostTrackingRaiseDegrees so it does not land short.
constexpr float kLostTrackingAimDistance = 500.f;
constexpr float kLostTrackingRaiseDegrees = 25.f;
constexpr float kMaxPitchDegrees = 89.f;
constexpr float kDegToRad = 0.0174532925f;

// The direction with its pitch raised by the given degrees, the heading kept.
FVector raised(const FVector& direction, float degrees) {
    FVector heading{ direction.X, direction.Y, 0.f };
    const float horizontal = static_cast<float>(heading.Magnitude());
    if (horizontal < 0.001f) {
        return direction;
    }
    heading = heading * (1.f / horizontal);
    const float pitch = std::atan2(static_cast<float>(direction.Z), horizontal) + degrees * kDegToRad;
    const float clamped_pitch = std::min(pitch, kMaxPitchDegrees * kDegToRad);
    return heading * std::cos(clamped_pitch) + FVector{ 0.f, 0.f, std::sin(clamped_pitch) };
}

const char* release_kind_name(HandRelease kind) {
    switch (kind) {
    case HandRelease::Tracked: return "tracked";
    case HandRelease::Still: return "still";
    default: return "fallback toss";
    }
}
// A projectile that would start in a wall starts this far in front of it, towards the head.
constexpr float kWallClearance = 8.f;

// The data table properties ThrowExplosive passes to InitializeDamageSettings.
constexpr ENUM_WeaponProperty kBlastRadiusProperty = ENUM_WeaponProperty::NewEnumerator8;
constexpr ENUM_WeaponProperty kBlastImpulseProperty = ENUM_WeaponProperty::NewEnumerator11;

// The wall trace ignores the pawn and the VR body. The array is allocated once and reused,
// because the engine keeps no reference to it.
TArray<AActor*>& wall_trace_ignored_actors(AActor* pawn, AActor* vr_body) {
    static TArray<AActor*> ignored{};
    if (ignored.Data == nullptr) {
        ignored.Data = (AActor**)API::FMalloc::get()->malloc(2 * sizeof(AActor*));
        ignored.MaxElements = 2;
    }
    ignored.Data[0] = pawn;
    ignored.Data[1] = vr_body;
    ignored.NumElements = 2;
    return ignored;
}

// ThrowExplosive clears the ready idle that TryArmExplosive set on the arms' anim instance.
// The VR hand copies the pawn's hand animation while it holds a grenade, so it shows there.
void clear_ready_idle(APAWN_Hacker_Simple_C* pawn) {
    USkeletalMeshComponent* mesh = nullptr;
    pawn->GetActionMeshComponent(&mesh);
    UAnimInstance* anim = mesh != nullptr ? mesh->GetAnimInstance() : nullptr;
    if (!PluginUtils::is_a<UCH_Hacker_AnimBP_C>(anim)) {
        API::get()->log_warn("[vr_throwable_launch][clear_ready_idle] No CH_Hacker_AnimBP on the action mesh");
        return;
    }
    bool cleared = false;
    static_cast<UCH_Hacker_AnimBP_C*>(anim)->SetOverrideIdleSequence(nullptr, false, &cleared);
}

FName none_name() {
    return UKismetStringLibrary::Conv_StringToName(L"None");
}

} // namespace

ThrowRelease VRThrowableLaunch::measure(const ThrowContext& context, const ThrowableProfile& profile,
                                        UITEM_HandheldExplosive_Base_C* item, VRHand hand) {
    const HandThrowMotion motion = VRHandMotion::throw_motion(hand);
    UITEM_ExplosiveBase_C* thrown = thrown_item(item);
    API::get()->log_warn("[vr_throwable_launch][measure] Hand speed %.0f units/s, spin lead %.1f deg, travel %.0f units, %d valid samples%s, %s, %s",
        motion.velocity.Magnitude(), motion.lead_degrees, motion.travel, motion.valid_samples,
        motion.lost ? " before tracking was lost" : "",
        motion.runtime_tracking ? "runtime tracking state" : "travel and speed checks", release_kind_name(motion.kind));
    ThrowRelease release{};
    release.profile = &profile;
    release.item = item;
    release.hand = hand;
    release.velocity = motion.kind == HandRelease::LostTracking
        ? lost_tracking_velocity(context, hand, thrown)
        : tracked_velocity(motion, profile, thrown);
    return release;
}

AExplosiveProjectile_Base_C* VRThrowableLaunch::throw_item(const ThrowContext& context, const ThrowRelease& release) {
    UITEM_HandheldExplosive_Base_C* item = release.item;
    release.profile->on_released(item);
    prepare_hands(context, release);

    UITEM_ExplosiveBase_C* removed = take_armed_item(item);
    if (removed == nullptr) {
        API::get()->log_error("[vr_throwable_launch][throw_item] No armed %s to throw", release.profile->name);
        return nullptr;
    }
    AExplosiveProjectile_Base_C* projectile = spawn_at_hand(context, removed, release.hand);
    if (projectile == nullptr) {
        API::get()->log_error("[vr_throwable_launch][throw_item] SpawnExplosive returned no %s", release.profile->name);
        return nullptr;
    }
    apply_damage_settings(item, projectile);
    const float speed = static_cast<float>(release.velocity.Magnitude());
    release.profile->on_spawned({ .item = item, .removed_item = removed, .projectile = projectile, .speed = speed });
    item->ArmTimestamp = -1.f;
    if (UPrimitiveComponent* body = physics_component(projectile)) {
        ThrowBodyClearance::begin(context.world, body);
        set_velocity(body, release);
    }
    else {
        API::get()->log_error("[vr_throwable_launch][throw_item] %s has no physics component", release.profile->name);
    }
    item->EVENT_OnThrowFinished();
    const FVector direction = speed > 0.f ? release.velocity * (1.f / speed) : FVector{};
    API::get()->log_warn("[vr_throwable_launch][throw_item] Threw %s at %.0f units/s, direction (%.2f, %.2f, %.2f)",
        release.profile->name, speed, direction.X, direction.Y, direction.Z);
    return projectile;
}

void VRThrowableLaunch::explode(const ThrowContext& context, const ThrowableProfile& profile, AExplosiveProjectile_Base_C* projectile) {
    projectile->SetExplosionIgnoresOwner(true);
    if (!VirtualCall::call(projectile, "DetonateExplosive")) {
        API::get()->log_error("[vr_throwable_launch][explode] %s has no DetonateExplosive", profile.name);
        return;
    }
    take_health(context.pawn, profile.in_hand_health_loss);
}

// ThrowExplosive before it takes the item: no fuse in the hand any more, no ready idle, the
// display mesh hidden, waiting to holster, and for the last item the next weapon equipped.
void VRThrowableLaunch::prepare_hands(const ThrowContext& context, const ThrowRelease& release) {
    UITEM_HandheldExplosive_Base_C* item = release.item;
    UKismetSystemLibrary::K2_ClearAndInvalidateTimerHandle(item, item->FuseTimerHandle);
    clear_ready_idle(context.pawn);

    USkeletalMeshComponent* display_mesh = nullptr;
    context.pawn->GetDisplayMeshComponent(&display_mesh);
    if (display_mesh != nullptr) {
        display_mesh->SetVisibility(false, false);
    }
    item->BeginWaitingToHolster(nullptr);

    int32 count = 0;
    item->GetTotalConsumableItemCount(&count);
    bool equipped = false;
    item->IsEquipped(&equipped);
    if (count <= 1 && equipped) {
        bool cycled = false;
        context.pawn->COMP_HackerInventory->CycleEquippedWeapon(false, nullptr, &cycled);
    }
}

// ThrowExplosive: the armed item is no longer active and one of it leaves the bag.
UITEM_ExplosiveBase_C* VRThrowableLaunch::take_armed_item(UITEM_HandheldExplosive_Base_C* item) {
    UITEM_ExplosiveBase_C* armed = nullptr;
    item->GetArmedExplosiveItem(&armed);
    if (armed == nullptr) {
        return nullptr;
    }
    item->SetActiveConsumableItem(nullptr);
    UInventoryBag_C* bag = nullptr;
    armed->GetBag(&bag);
    if (bag == nullptr) {
        return nullptr;
    }
    UITEM_Base_C* removed = nullptr;
    bag->RemoveItemCount(armed, 1, &removed);
    return PluginUtils::is_a<UITEM_ExplosiveBase_C>(removed) ? static_cast<UITEM_ExplosiveBase_C*>(removed) : nullptr;
}

AExplosiveProjectile_Base_C* VRThrowableLaunch::spawn_at_hand(const ThrowContext& context, UITEM_ExplosiveBase_C* removed, VRHand hand) {
    USceneComponent* controller = VRHandMotion::controller(context.vr_body, hand);
    if (controller == nullptr) {
        return nullptr;
    }
    const FVector location = clear_of_walls(context, controller->K2_GetComponentLocation());
    const FTransform transform = UKismetMathLibrary::MakeTransform(
        location, controller->K2_GetComponentRotation(), FVector{ 1.f, 1.f, 1.f });
    AExplosiveProjectile_Base_C* projectile = nullptr;
    removed->SpawnExplosive(transform, context.pawn, &projectile);
    return projectile;
}

// ThrowExplosive: damage, armour penetration, blast radius and impulse of the weapon's mode.
void VRThrowableLaunch::apply_damage_settings(UITEM_HandheldExplosive_Base_C* item, AExplosiveProjectile_Base_C* projectile) {
    FSTRUCT_WeaponMode mode{};
    item->GetCurrentMode(&mode);
    int32 blast_radius = 0;
    int32 blast_impulse = 0;
    UInventoryFunctionLibrary_C::GetWeaponPropertyValueByType(mode, kBlastRadiusProperty, item, &blast_radius);
    UInventoryFunctionLibrary_C::GetWeaponPropertyValueByType(mode, kBlastImpulseProperty, item, &blast_impulse);
    projectile->InitializeDamageSettings(
        mode.DamageType_70_9F41FFCF441163082BF9739480CD394F,
        mode.DamageValue_73_607B55664802A4E9E67EC2BED8FFD899,
        mode.ArmorPenetration_94_66E51EDB44D60D28213E28884B7DE1CC,
        blast_radius, blast_impulse);
}

// Through the most derived GetExplosivePhysicsComponent: the base class returns nullptr.
UPrimitiveComponent* VRThrowableLaunch::physics_component(AExplosiveProjectile_Base_C* projectile) {
    Params::ExplosiveProjectile_Base_C_GetExplosivePhysicsComponent params{};
    VirtualCall::call(projectile, "GetExplosivePhysicsComponent", params);
    return params.PhysicsComponent;
}

void VRThrowableLaunch::set_velocity(UPrimitiveComponent* body, const ThrowRelease& release) {
    body->SetPhysicsLinearVelocity(release.velocity, false, none_name());
}

// GetIdealSpawnTransform keeps the vanilla spawn point out of walls with a trace from the
// head; this does the same for the hand, with a trace from the pawn's centre. The camera is
// no start for it: the mod attaches it to the right hand or the weapon barrel.
FVector VRThrowableLaunch::clear_of_walls(const ThrowContext& context, const FVector& target) {
    const FVector start = context.pawn->K2_GetActorLocation();
    FHitResult hit{};
    const bool blocked = UKismetSystemLibrary::LineTraceSingle(
        context.world, start, target, ETraceTypeQuery::TraceTypeQuery1, false,
        wall_trace_ignored_actors(context.pawn, context.vr_body), EDrawDebugTrace::None, &hit, true,
        FLinearColor{}, FLinearColor{}, 0.f);
    if (!blocked) {
        return target;
    }
    const FVector towards_body = (start - target).GetNormalized();
    return FVector(hit.Location) + towards_body * kWallClearance;
}

// The inventory item that is thrown: the armed one, or before arming the class defaults of the
// handheld's consumable. Its ThrowSpeed and TossSpeed are the vanilla throw and toss speeds.
UITEM_ExplosiveBase_C* VRThrowableLaunch::thrown_item(UITEM_HandheldExplosive_Base_C* item) {
    UITEM_ExplosiveBase_C* armed = nullptr;
    item->GetArmedExplosiveItem(&armed);
    if (armed == nullptr && item->ConsumableItemClass != nullptr) {
        armed = static_cast<UITEM_ExplosiveBase_C*>(item->ConsumableItemClass->DefaultObject);
    }
    return armed;
}

// The hand's direction at the profile's launch speed for the hand speed, never faster than the
// vanilla throw (ThrowSpeed, 1200 for the frag grenade).
FVector VRThrowableLaunch::tracked_velocity(const HandThrowMotion& motion, const ThrowableProfile& profile, UITEM_ExplosiveBase_C* thrown) {
    const float hand_speed = static_cast<float>(motion.velocity.Magnitude());
    if (hand_speed <= 0.f) {
        return {};
    }
    const FVector velocity = motion.velocity * (launch_speed(profile, hand_speed) / hand_speed);
    const float max_speed = thrown != nullptr ? thrown->ThrowSpeed : 0.f;
    return max_speed > 0.f ? clamped(velocity, max_speed) : velocity;
}

// The curve described at ThrowableProfile::speed_scale.
float VRThrowableLaunch::launch_speed(const ThrowableProfile& profile, float hand_speed) {
    const float above = hand_speed - profile.gain_start_speed;
    if (above <= 0.f || profile.gain_start_speed <= 0.f) {
        return profile.speed_scale * hand_speed;
    }
    return profile.speed_scale * (hand_speed + profile.speed_gain * above * above / profile.gain_start_speed);
}

// Without tracking the hand's motion is unknown. The item is tossed at the vanilla toss speed
// (TossSpeed, 800 for the frag grenade) from the throwing side's hip joint of the VR body
// towards the point kLostTrackingAimDistance along the view of the VR body's HMD component,
// kLostTrackingRaiseDegrees higher.
FVector VRThrowableLaunch::lost_tracking_velocity(const ThrowContext& context, VRHand hand, UITEM_ExplosiveBase_C* thrown) {
    if (context.vr_body == nullptr || thrown == nullptr) {
        return {};
    }
    USceneComponent* hmd = context.vr_body->HMDComponent();
    USkeletalMeshComponent* body = context.vr_body->VRBodyMesh();
    if (hmd == nullptr || body == nullptr) {
        return {};
    }
    const FVector target = hmd->K2_GetComponentLocation() + hmd->GetForwardVector() * kLostTrackingAimDistance;
    const wchar_t* hip_bone = hand == VRHand::Left ? L"LeftUpLeg" : L"RightUpLeg";
    const FVector hip = body->GetSocketLocation(UKismetStringLibrary::Conv_StringToName(hip_bone));
    return raised((target - hip).GetNormalized(), kLostTrackingRaiseDegrees) * thrown->TossSpeed;
}

FVector VRThrowableLaunch::clamped(const FVector& vector, float max_length) {
    const float length = static_cast<float>(vector.Magnitude());
    return length > max_length ? vector * (max_length / length) : vector;
}

// Sets the health directly, so the loss is exactly this part of the maximum. A damage mod
// would be changed by armour and difficulty.
void VRThrowableLaunch::take_health(APAWN_Hacker_Simple_C* pawn, float part_of_max) {
    UCOMP_AttribManager_C* attributes = pawn->COMP_AttribManager;
    UAttribInstance* health = attributes != nullptr ? attributes->GetAttribInstance(attributes->GetHealthAttrib()) : nullptr;
    if (health == nullptr) {
        API::get()->log_error("[vr_throwable_launch][take_health] No health attribute");
        return;
    }
    const float before = health->GetBaseValue();
    const float loss = health->GetMaxValue() * part_of_max;
    health->SetBaseValue(before - loss);
    API::get()->log_warn("[vr_throwable_launch][take_health] Health %.1f -> %.1f (max %.1f)",
        before, health->GetBaseValue(), health->GetMaxValue());
}
