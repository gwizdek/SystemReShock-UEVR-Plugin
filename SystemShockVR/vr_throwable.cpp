#include "vr_throwable.hpp"

#include "SDK/PAWN_Hacker_Simple_classes.hpp"
#include "SDK/COMP_HackerInventory_classes.hpp"
#include "SDK/ITEM_HandheldExplosive_Base_classes.hpp"
#include "SDK/StreamingSaveGameSystem_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"
#include "BridgeSDK/_BP_HandInteractionComponent_classes.hpp"

#include "uevr/API.hpp"
#include "vr_throwable_profiles.hpp"
#include "vr_throwable_body_clearance.hpp"

using namespace SDK;
using namespace uevr;

VRThrowable::HandState VRThrowable::s_left{};
VRThrowable::HandState VRThrowable::s_right{};

namespace {

// The game refuses to arm while the weapon is obstructed or the player is busy; then no arm
// animation starts and the hand goes back to idle after this many seconds.
constexpr float kArmingTimeout = 2.f;

} // namespace

ThrowInputResult VRThrowable::handle_input(const ThrowContext& context, VRHand hand, const ThrowButtons& buttons) {
    const Held current = held(context, hand);
    if (current.item == nullptr) {
        state(hand) = {};
        return {};
    }
    ThrowInputResult result{};
    result.mute_trigger = true;
    if (buttons.trigger_pressed && buttons.grip_down && state(hand).phase == Phase::Idle) {
        start_arming(context, hand);
    }
    if (buttons.grip_released) {
        result.grip_release_used = use_grip_release(context, hand, current);
    }
    return result;
}

void VRThrowable::handle_tick(const ThrowContext& context) {
    ThrowBodyClearance::handle_tick(context.world);
    update_hand(context, VRHand::Left);
    update_hand(context, VRHand::Right);
}

void VRThrowable::reset() {
    s_left = {};
    s_right = {};
    ThrowBodyClearance::reset();
}

// The throwable the hand holds, as the VR body's hand interaction knows it.
VRThrowable::Held VRThrowable::held(const ThrowContext& context, VRHand hand) {
    if (context.vr_body == nullptr || context.pawn == nullptr) {
        return {};
    }
    U_BP_HandInteractionComponent_C* interaction =
        hand == VRHand::Left ? context.vr_body->HandInteractionLeft() : context.vr_body->HandInteractionRight();
    UITEM_WeaponBase_C* weapon = interaction != nullptr ? interaction->WeaponRef() : nullptr;
    const ThrowableProfile* profile = ThrowableProfiles::find(weapon);
    if (profile == nullptr) {
        return {};
    }
    return { static_cast<UITEM_HandheldExplosive_Base_C*>(weapon), profile };
}

VRThrowable::HandState& VRThrowable::state(VRHand hand) {
    return hand == VRHand::Left ? s_left : s_right;
}

// The clock of the game's arm timestamps and fuse timers.
float VRThrowable::play_time(const ThrowContext& context) {
    return UStreamingSaveGameFunctionLibrary::GetPlayTimeInSeconds(context.world);
}

void VRThrowable::update_hand(const ThrowContext& context, VRHand hand) {
    HandState& hand_state = state(hand);
    const Held current = held(context, hand);
    if (current.item == nullptr) {
        hand_state = {};
        return;
    }
    const bool armed = current.item->ArmTimestamp > 0.f;
    if (hand_state.phase == Phase::Arming) {
        if (armed) {
            take_over_fuse(context, hand_state, current.item);
            hand_state.phase = Phase::Armed;
        }
        else if (play_time(context) - hand_state.arming_started > kArmingTimeout) {
            API::get()->log_warn("[vr_throwable][update_hand] The game did not arm the %s hand's item", VRControllers::hand_name(hand));
            hand_state = {};
        }
        return;
    }
    if (hand_state.phase != Phase::Armed) {
        return;
    }
    if (!armed) {
        // The game disarmed it, for example when the weapon was switched.
        hand_state = {};
    }
    else if (hand_state.release_pending) {
        throw_from_hand(context, hand, current, hand_state.release_velocity);
    }
    else if (hand_state.fuse_deadline > 0.f && play_time(context) >= hand_state.fuse_deadline) {
        explode_in_hand(context, hand, current);
    }
}

// The game's primary attack, as the trigger would start it: HandlePrimaryAttack checks that
// the weapon is not obstructed and the MFD closed, then queues the arm animation.
void VRThrowable::start_arming(const ThrowContext& context, VRHand hand) {
    HandState& hand_state = state(hand);
    hand_state.phase = Phase::Arming;
    hand_state.release_pending = false;
    hand_state.arming_started = play_time(context);
    context.pawn->COMP_HackerInventory->HandlePrimaryAttack(true);
    API::get()->log_warn("[vr_throwable][start_arming] Arming in the %s hand", VRControllers::hand_name(hand));
}

// The hand's velocity is taken when the grip opens, also when the item is thrown only once armed.
bool VRThrowable::use_grip_release(const ThrowContext& context, VRHand hand, const Held& current) {
    HandState& hand_state = state(hand);
    if (hand_state.phase == Phase::Idle) {
        return false;
    }
    const ControllerState& controller = VRControllers::get(hand);
    const FVector velocity = controller.velocity;
    API::get()->log_warn("[vr_throwable][use_grip_release] %s hand let go at %.0f units/s, runtime tracking: %s",
        VRControllers::hand_name(hand), velocity.Magnitude(), VRControllers::tracking_name(controller.tracking));
    if (hand_state.phase == Phase::Armed) {
        throw_from_hand(context, hand, current, velocity);
    }
    else {
        hand_state.release_velocity = velocity;
        hand_state.release_pending = true;
    }
    return true;
}

// TryArmExplosive starts FuseTimerHandle, which would make the game throw the item when it
// runs out. The plugin stops it and keeps its end time instead.
void VRThrowable::take_over_fuse(const ThrowContext& context, HandState& hand_state, UITEM_HandheldExplosive_Base_C* item) {
    if (!UKismetSystemLibrary::K2_IsTimerActiveHandle(item, item->FuseTimerHandle)) {
        hand_state.fuse_deadline = -1.f;
        API::get()->log_warn("[vr_throwable][take_over_fuse] Armed; no fuse in the hand");
        return;
    }
    const float remaining = UKismetSystemLibrary::K2_GetTimerRemainingTimeHandle(item, item->FuseTimerHandle);
    UKismetSystemLibrary::K2_ClearAndInvalidateTimerHandle(item, item->FuseTimerHandle);
    hand_state.fuse_deadline = play_time(context) + remaining;
    API::get()->log_warn("[vr_throwable][take_over_fuse] Armed; fuse runs out in %.2f s", remaining);
}

void VRThrowable::throw_from_hand(const ThrowContext& context, VRHand hand, const Held& current, const FVector& hand_velocity) {
    const ThrowRelease release{
        .profile = current.profile,
        .item = current.item,
        .hand = hand,
        .velocity = ThrowableProfiles::launch_velocity(*current.profile, hand_velocity),
    };
    state(hand) = {};
    VRThrowableLaunch::throw_item(context, release);
}

void VRThrowable::explode_in_hand(const ThrowContext& context, VRHand hand, const Held& current) {
    state(hand) = {};
    API::get()->log_warn("[vr_throwable][explode_in_hand] The %s exploded in the %s hand", current.profile->name, VRControllers::hand_name(hand));
    ThrowRelease release{};
    release.profile = current.profile;
    release.item = current.item;
    release.hand = hand;
    if (AExplosiveProjectile_Base_C* projectile = VRThrowableLaunch::throw_item(context, release)) {
        VRThrowableLaunch::explode(context, *current.profile, projectile);
    }
}
