#include "vr_offhand_explosive.hpp"

#include "SDK/ITEM_HandheldExplosive_Base_classes.hpp"
#include "SDK/ITEM_ExplosiveBase_classes.hpp"
#include "SDK/StreamingSaveGameSystem_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"
#include "BridgeSDK/_BP_ExplosivesHandlerComponent_classes.hpp"

#include "uevr/API.hpp"
#include "vr_throwable_profiles.hpp"

using namespace SDK;
using namespace uevr;

UITEM_HandheldExplosive_Base_C* VROffhandExplosive::held(const ThrowContext& context, VRHand hand) {
    U_BP_ExplosivesHandlerComponent_C* explosives = handler(context, hand);
    return explosives != nullptr ? explosives->HeldExplosive() : nullptr;
}

bool VROffhandExplosive::is_armed(const ThrowContext& context, VRHand hand) {
    U_BP_ExplosivesHandlerComponent_C* explosives = handler(context, hand);
    return explosives != nullptr && explosives->bHeldExplosiveArmed();
}

void VROffhandExplosive::set_armed(const ThrowContext& context, VRHand hand, bool armed) {
    U_BP_ExplosivesHandlerComponent_C* explosives = handler(context, hand);
    if (explosives == nullptr) {
        return;
    }
    explosives->SetHeldExplosiveArmed(armed);
    API::get()->log_warn("[vr_offhand_explosive][set_armed] %s hand: %s",
        VRControllers::hand_name(hand), armed ? "armed" : "disarmed");
}

// In the order of ThrowExplosive: one item of the stack the game would consume next leaves the
// bag right before the spawn.
AExplosiveProjectile_Base_C* VROffhandExplosive::throw_item(const ThrowContext& context, const ThrowRelease& release) {
    UITEM_ConsumableBase_C* stack = nullptr;
    release.item->GetBestSlottedItemToConsume(&stack);
    UITEM_ExplosiveBase_C* removed = VRThrowableLaunch::take_one(stack);
    AExplosiveProjectile_Base_C* projectile = nullptr;
    if (removed != nullptr) {
        const float now = UStreamingSaveGameFunctionLibrary::GetPlayTimeInSeconds(context.world);
        projectile = VRThrowableLaunch::launch(context, release, { .removed = removed, .armed_time = now, .last_beep_time = now });
    }
    else {
        API::get()->log_warn("[vr_offhand_explosive][throw_item] No %s left to throw from the %s hand",
            release.profile->name, VRControllers::hand_name(release.hand));
    }
    let_go(context, release.hand);
    return projectile;
}

void VROffhandExplosive::let_go(const ThrowContext& context, VRHand hand) {
    U_BP_ExplosivesHandlerComponent_C* explosives = handler(context, hand);
    if (explosives == nullptr || explosives->HeldExplosive() == nullptr) {
        return;
    }
    explosives->ReleaseHeldExplosive();
    API::get()->log_warn("[vr_offhand_explosive][let_go] %s hand let go of its explosive", VRControllers::hand_name(hand));
}

void VROffhandExplosive::set_in_play(const ThrowContext& context, bool in_play) {
    if (!UKismetSystemLibrary::IsValid(context.vr_body)) {
        return;
    }
    if (!in_play) {
        let_go(context, VRHand::Left);
        let_go(context, VRHand::Right);
    }
    context.vr_body->SetExplosiveSlotEnabled(in_play);
}

U_BP_ExplosivesHandlerComponent_C* VROffhandExplosive::handler(const ThrowContext& context, VRHand hand) {
    if (!UKismetSystemLibrary::IsValid(context.vr_body)) {
        return nullptr;
    }
    return hand == VRHand::Left ? context.vr_body->ExplosivesHandlerLeft() : context.vr_body->ExplosivesHandlerRight();
}
