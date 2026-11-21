#include "vr_throwable_launch.hpp"

#include "SDK/PAWN_Hacker_Simple_classes.hpp"
#include "SDK/COMP_HackerInventory_classes.hpp"
#include "SDK/CH_Hacker_AnimBP_classes.hpp"
#include "SDK/ITEM_HandheldExplosive_Base_classes.hpp"
#include "SDK/ITEM_HandheldExplosive_Base_parameters.hpp"
#include "SDK/ITEM_ExplosiveBase_classes.hpp"
#include "SDK/WEAPON_GrenadeManager_classes.hpp"
#include "SDK/InventoryBag_classes.hpp"
#include "SDK/InventoryFunctionLibrary_classes.hpp"
#include "SDK/STRUCT_WeaponMode_structs.hpp"
#include "SDK/ENUM_WeaponProperty_structs.hpp"
#include "SDK/ExplosiveProjectile_Base_classes.hpp"
#include "SDK/ExplosiveProjectile_Base_parameters.hpp"
#include "SDK/HeadMountedDisplay_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"

#include "uevr/API.hpp"
#include "plugin_utils.hpp"
#include "virtual_call.hpp"
#include "vr_throwable_profiles.hpp"
#include "vr_throwable_body_clearance.hpp"

using namespace SDK;
using namespace uevr;

namespace {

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

// ThrowExplosive clears the ready idle that TryArmExplosive set on the arms' anim instance;
// TryDisarmExplosive does not.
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

AExplosiveProjectile_Base_C* VRThrowableLaunch::throw_item(const ThrowContext& context, const ThrowRelease& release) {
    UITEM_HandheldExplosive_Base_C* item = release.item;
    release.profile->on_released(item);
    prepare_hands(context, release);

    const ThrownItem thrown = take_armed_item(item);
    if (thrown.removed == nullptr) {
        API::get()->log_error("[vr_throwable_launch][throw_item] No armed %s to throw", release.profile->name);
        return nullptr;
    }
    AExplosiveProjectile_Base_C* projectile = launch(context, release, thrown);
    if (projectile != nullptr) {
        item->ArmTimestamp = -1.f;
    }
    return projectile;
}

AExplosiveProjectile_Base_C* VRThrowableLaunch::launch(const ThrowContext& context, const ThrowRelease& release,
                                                       const ThrownItem& thrown) {
    AExplosiveProjectile_Base_C* projectile = spawn_at_hand(context, thrown.removed, release);
    if (projectile == nullptr) {
        API::get()->log_error("[vr_throwable_launch][launch] SpawnExplosive returned no %s", release.profile->name);
        return nullptr;
    }
    apply_damage_settings(release.item, projectile);
    const float speed = static_cast<float>(release.velocity.Magnitude());
    release.profile->on_spawned({ .item = release.item, .removed_item = thrown.removed, .projectile = projectile,
        .speed = speed, .armed_time = thrown.armed_time, .last_beep_time = thrown.last_beep_time });
    if (UPrimitiveComponent* body = physics_component(projectile)) {
        ThrowBodyClearance::begin(context.world, body);
        set_velocity(body, release);
    }
    else {
        API::get()->log_error("[vr_throwable_launch][launch] %s has no physics component", release.profile->name);
    }
    log_throw(context, release, speed);
    return projectile;
}

void VRThrowableLaunch::finish_throw(UITEM_HandheldExplosive_Base_C* item) {
    item->EVENT_OnThrowFinished();
}

std::optional<FVector> VRThrowableLaunch::hand_spawn_location(const ThrowContext& context, VRHand hand) {
    USceneComponent* controller = VRControllers::component(context.vr_body, hand);
    if (controller == nullptr) {
        return std::nullopt;
    }
    return clear_of_walls(context, controller->K2_GetComponentLocation());
}

// The launch direction next to where the hand and the head point, to compare the throw with
// what the player aimed at.
void VRThrowableLaunch::log_throw(const ThrowContext& context, const ThrowRelease& release, float speed) {
    const FVector direction = speed > 0.f ? release.velocity * (1.f / speed) : FVector{};
    const FRotator launch = UKismetMathLibrary::Conv_VectorToRotator(direction);
    USceneComponent* controller = VRControllers::component(context.vr_body, release.hand);
    USceneComponent* head = context.vr_body != nullptr ? context.vr_body->HMDComponent() : nullptr;
    const FRotator hand = controller != nullptr ? controller->K2_GetComponentRotation() : FRotator{};
    const FRotator view = head != nullptr ? head->K2_GetComponentRotation() : FRotator{};
    API::get()->log_warn("[vr_throwable_launch][throw_item] Threw %s at %.0f units/s, direction (%.2f, %.2f, %.2f), "
        "launch pitch %.1f yaw %.1f, hand pitch %.1f yaw %.1f roll %.1f, head pitch %.1f yaw %.1f",
        release.profile->name, speed, direction.X, direction.Y, direction.Z, launch.Pitch, launch.Yaw,
        hand.Pitch, hand.Yaw, hand.Roll, view.Pitch, view.Yaw);
}

// The most derived TryDisarmExplosive: the grenade manager's stops the fuse beep, the base's
// clears the fuse, ArmTimestamp and the armed item, but only while the ready idle is set. It
// leaves the ready idle, so the arms go back to their idle here.
bool VRThrowableLaunch::disarm(const ThrowContext& context, UITEM_HandheldExplosive_Base_C* item) {
    Params::ITEM_HandheldExplosive_Base_C_TryDisarmExplosive params{};
    if (!VirtualCall::call(item, "TryDisarmExplosive", params) || !params.Success) {
        return false;
    }
    clear_ready_idle(context.pawn);
    return true;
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

// ThrowExplosive: the armed item is no longer active and one of it leaves the bag. The fuse
// continues from the handheld's ArmTimestamp, which keep_hot holds at "now", and a grenade
// manager's last beep.
ThrownItem VRThrowableLaunch::take_armed_item(UITEM_HandheldExplosive_Base_C* item) {
    UITEM_ExplosiveBase_C* armed = nullptr;
    item->GetArmedExplosiveItem(&armed);
    if (armed == nullptr) {
        return {};
    }
    item->SetActiveConsumableItem(nullptr);
    const float last_beep = PluginUtils::is_a<UWEAPON_GrenadeManager_C>(item)
        ? static_cast<UWEAPON_GrenadeManager_C*>(item)->LastFuseBeepTimestamp
        : item->ArmTimestamp;
    return { .removed = take_one(armed), .armed_time = item->ArmTimestamp, .last_beep_time = last_beep };
}

UITEM_ExplosiveBase_C* VRThrowableLaunch::take_one(UITEM_ConsumableBase_C* stack) {
    UInventoryBag_C* bag = nullptr;
    if (stack != nullptr) {
        stack->GetBag(&bag);
    }
    if (bag == nullptr) {
        return nullptr;
    }
    UITEM_Base_C* removed = nullptr;
    bag->RemoveItemCount(stack, 1, &removed);
    return PluginUtils::is_a<UITEM_ExplosiveBase_C>(removed) ? static_cast<UITEM_ExplosiveBase_C*>(removed) : nullptr;
}

AExplosiveProjectile_Base_C* VRThrowableLaunch::spawn_at_hand(const ThrowContext& context, UITEM_ExplosiveBase_C* removed,
                                                             const ThrowRelease& release) {
    USceneComponent* controller = VRControllers::component(context.vr_body, release.hand);
    const std::optional<FVector> location = hand_spawn_location(context, release.hand);
    if (controller == nullptr || !location) {
        return nullptr;
    }
    const FTransform transform = UKismetMathLibrary::MakeTransform(
        *location, spawn_rotation(*release.profile, *controller), FVector{ 1.f, 1.f, 1.f });
    AExplosiveProjectile_Base_C* projectile = nullptr;
    removed->SpawnExplosive(transform, context.pawn, &projectile);
    return projectile;
}

// The hand's rotation, or only its yaw for a profile that spawns level.
FRotator VRThrowableLaunch::spawn_rotation(const ThrowableProfile& profile, const USceneComponent& controller) {
    FRotator rotation = controller.K2_GetComponentRotation();
    if (profile.spawn_level) {
        rotation.Pitch = 0.f;
        rotation.Roll = 0.f;
    }
    return rotation;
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
