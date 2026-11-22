#include "vr_throwable.hpp"

#include "SDK/PAWN_Hacker_Simple_classes.hpp"
#include "SDK/COMP_HackerInventory_classes.hpp"
#include "SDK/COMP_ActionManager_classes.hpp"
#include "SDK/ITEM_HandheldExplosive_Base_classes.hpp"
#include "SDK/StreamingSaveGameSystem_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"
#include "BridgeSDK/_BP_HandInteractionComponent_classes.hpp"

#include "uevr/API.hpp"
#include "vr_throwable_profiles.hpp"
#include "vr_throwable_body_clearance.hpp"
#include "vr_offhand_explosive.hpp"
#include "vr_body.hpp"

using namespace SDK;
using namespace uevr;

VRThrowable::HandState VRThrowable::s_left{};
VRThrowable::HandState VRThrowable::s_right{};

namespace {

// The game refuses to arm while the weapon is obstructed or the player is busy; then no arm
// animation starts and the hand goes back to idle after this many seconds.
constexpr float kArmingTimeout = 2.f;

// The priority (High) and queue time ITEM_HandheldExplosive_Base.Activate queues the arm
// animation with.
constexpr ENUM_ActionPriority kArmAnimationPriority = ENUM_ActionPriority::NewEnumerator2;
constexpr float kArmAnimationQueueTime = 0.25f;

} // namespace

ThrowInputResult VRThrowable::handle_input(const ThrowContext& context, VRHand hand, const ThrowButtons& buttons) {
    const Held current = held(context, hand);
    if (current.item == nullptr) {
        state(hand) = {};
        return {};
    }
    ThrowInputResult result{};
    result.mute_trigger = true;
    if (buttons.trigger_pressed) {
        use_trigger(context, hand, buttons, current);
    }
    if (buttons.grip_released) {
        result.grip_release_used = use_grip_release(context, hand, current);
    }
    return result;
}

void VRThrowable::handle_tick(const ThrowContext& context) {
    sync_body_flags(context);
    ThrowBodyClearance::handle_tick(context.world);
    update_hand(context, VRHand::Left);
    update_hand(context, VRHand::Right);
}

void VRThrowable::reset() {
    s_left = {};
    s_right = {};
    ThrowBodyClearance::reset();
}

// The plugin window changes the grenade and mine settings outside the game thread; the VR body
// gets them here, on the game thread.
void VRThrowable::sync_body_flags(const ThrowContext& context) {
    if (context.vr_body == nullptr) {
        return;
    }
    if (context.vr_body->bPhysicalGrenadeThrow() != ThrowableProfiles::physical_grenade_throw() ||
        context.vr_body->bPhysicalMineThrow() != ThrowableProfiles::physical_mine_throw()) {
        VRBody::apply_physical_throw_flags(context.vr_body);
    }
}

// The throwable the hand holds: the explosive of the hand's explosives handler, else the
// equipped weapon as the VR body's hand interaction knows it.
VRThrowable::Held VRThrowable::held(const ThrowContext& context, VRHand hand) {
    if (context.vr_body == nullptr || context.pawn == nullptr) {
        return {};
    }
    if (UITEM_HandheldExplosive_Base_C* explosive = VROffhandExplosive::held(context, hand)) {
        const ThrowableProfile* profile = ThrowableProfiles::find(explosive);
        return profile != nullptr ? Held{ explosive, profile, Source::Handler } : Held{};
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

// The clock of the game's arm timestamps, fuse timers and fuse beep.
float VRThrowable::play_time(const ThrowContext& context) {
    return UStreamingSaveGameFunctionLibrary::GetPlayTimeInSeconds(context.world);
}

// The handler's item has no arm animation to wait for: its phase follows the handler's armed
// state, which the handler also clears when it lets go, for example when the type runs out.
void VRThrowable::update_hand(const ThrowContext& context, VRHand hand) {
    HandState& hand_state = state(hand);
    const Held current = held(context, hand);
    if (current.item == nullptr) {
        hand_state = {};
    }
    else if (current.source == Source::Handler) {
        hand_state = {};
        hand_state.phase = VROffhandExplosive::is_armed(context, hand) ? Phase::Armed : Phase::Idle;
    }
    else {
        update_equipped(context, hand, current);
    }
}

void VRThrowable::update_equipped(const ThrowContext& context, VRHand hand, const Held& current) {
    HandState& hand_state = state(hand);
    const bool armed = current.item->ArmTimestamp > 0.f;
    if (hand_state.phase == Phase::Arming) {
        if (armed) {
            stop_game_fuse(current.item);
            keep_hot(context, current.item);
            hand_state.phase = Phase::Armed;
        }
        else if (play_time(context) - hand_state.arming_started > kArmingTimeout) {
            API::get()->log_warn("[vr_throwable][update_hand] The game did not arm the %s hand's item", VRControllers::hand_name(hand));
            hand_state = {};
        }
        return;
    }
    if (hand_state.phase == Phase::Disarming) {
        update_disarming(context, hand, current, armed);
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
        finish_release(context, hand, current, hand_state.release);
    }
    else {
        keep_hot(context, current.item);
    }
}

// The first press with the grip held arms; a press while armed disarms. A press while the arm
// animation runs does nothing: the game can only disarm an armed item.
void VRThrowable::use_trigger(const ThrowContext& context, VRHand hand, const ThrowButtons& buttons, const Held& current) {
    const Phase phase = state(hand).phase;
    if (phase == Phase::Idle && buttons.grip_down) {
        start_arming(context, hand, current);
    }
    else if (phase == Phase::Armed) {
        disarm(context, hand, current);
    }
}

// The handler arms its item at once. An equipped item gets the game's primary attack, as the
// trigger would start it: HandlePrimaryAttack checks that the weapon is not obstructed and the
// MFD closed, then queues the arm animation.
void VRThrowable::start_arming(const ThrowContext& context, VRHand hand, const Held& current) {
    HandState& hand_state = state(hand);
    if (current.source == Source::Handler) {
        VROffhandExplosive::set_armed(context, hand, true);
        hand_state = {};
        hand_state.phase = Phase::Armed;
        return;
    }
    hand_state.phase = Phase::Arming;
    hand_state.release_pending = false;
    hand_state.arming_started = play_time(context);
    context.pawn->COMP_HackerInventory->HandlePrimaryAttack(true);
    API::get()->log_warn("[vr_throwable][start_arming] Arming in the %s hand", VRControllers::hand_name(hand));
}

// The handler disarms its item at once. The game has no disarm animation, so the equipped item
// plays its arm animation again, queued as Activate queues it, and is disarmed when the
// animation ends (update_disarming). The arm message in the animation
// (ReceiveAnimationMessage → TryArmExplosive) does nothing while the item is still armed.
void VRThrowable::disarm(const ThrowContext& context, VRHand hand, const Held& current) {
    if (current.source == Source::Handler) {
        VROffhandExplosive::set_armed(context, hand, false);
        state(hand) = {};
        API::get()->log_warn("[vr_throwable][disarm] Disarmed the %s in the %s hand", current.profile->name, VRControllers::hand_name(hand));
        return;
    }
    if (UAnimMontage* montage = current.item->CachedArmExplosiveMontage) {
        context.pawn->COMP_ActionManager->TryQueueAction(montage, kArmAnimationPriority, kArmAnimationQueueTime);
    }
    HandState& hand_state = state(hand);
    hand_state.phase = Phase::Disarming;
    hand_state.release_pending = false;
    API::get()->log_warn("[vr_throwable][disarm] Disarming the %s in the %s hand", current.profile->name, VRControllers::hand_name(hand));
}

// Disarms once the arm animation is neither playing nor waiting in the action queue, also when
// the game did not queue it.
void VRThrowable::update_disarming(const ThrowContext& context, VRHand hand, const Held& current, bool armed) {
    if (!armed) {
        // The game disarmed it, for example when the weapon was switched.
        state(hand) = {};
        return;
    }
    keep_hot(context, current.item);
    if (!is_arm_animation_running(context, current.item)) {
        finish_disarm(context, hand, current);
    }
}

bool VRThrowable::is_arm_animation_running(const ThrowContext& context, UITEM_HandheldExplosive_Base_C* item) {
    UAnimMontage* montage = item->CachedArmExplosiveMontage;
    if (montage == nullptr) {
        return false;
    }
    UCOMP_ActionManager_C* actions = context.pawn->COMP_ActionManager;
    bool playing = false;
    bool queued = false;
    actions->IsMontageCurrentlyPlaying(montage, &playing);
    actions->IsActionQueuedWithMontage(montage, &queued);
    return playing || queued;
}

// The hand stays armed when the game refuses, so the grenade can still be thrown.
void VRThrowable::finish_disarm(const ThrowContext& context, VRHand hand, const Held& current) {
    if (!VRThrowableLaunch::disarm(context, current.item)) {
        API::get()->log_error("[vr_throwable][finish_disarm] The game did not disarm the %s hand's %s",
            VRControllers::hand_name(hand), current.profile->name);
        state(hand).phase = Phase::Armed;
        return;
    }
    state(hand) = {};
    API::get()->log_warn("[vr_throwable][finish_disarm] Disarmed the %s in the %s hand", current.profile->name, VRControllers::hand_name(hand));
}

// The hand's velocity is taken when the grip opens, also when the item is thrown only once armed.
bool VRThrowable::use_grip_release(const ThrowContext& context, VRHand hand, const Held& current) {
    HandState& hand_state = state(hand);
    if (hand_state.phase == Phase::Idle) {
        return false;
    }
    // A release while disarming does nothing more: the item stays in the hand. It is still
    // armed, so the plugin's own release actions, such as the holster gesture, must not run.
    if (hand_state.phase == Phase::Disarming) {
        return true;
    }
    const ReleaseMotion motion = release_motion(context, hand);
    if (current.source == Source::Handler && !motion.tracked) {
        API::get()->log_warn("[vr_throwable][use_grip_release] The %s hand was not tracked at the release; letting go without a throw",
            VRControllers::hand_name(hand));
        hand_state = {};
        return false;
    }
    if (hand_state.phase == Phase::Armed) {
        finish_release(context, hand, current, motion);
    }
    else {
        hand_state.release = motion;
        hand_state.release_pending = true;
    }
    return true;
}

// An untracked hand's motion is the runtime's estimate, which drifts. The item is disarmed and
// stays in the hand, for the player to arm and throw again.
void VRThrowable::finish_release(const ThrowContext& context, VRHand hand, const Held& current, const ReleaseMotion& motion) {
    if (motion.tracked) {
        throw_from_hand(context, hand, current, motion);
        return;
    }
    API::get()->log_warn("[vr_throwable][finish_release] The %s hand was not tracked at the release; disarming instead of throwing",
        VRControllers::hand_name(hand));
    state(hand).release_pending = false;
    disarm(context, hand, current);
}

// The pawn's velocity from its movement component, so a step of the player's real body does
// not count.
VRThrowable::ReleaseMotion VRThrowable::release_motion(const ThrowContext& context, VRHand hand) {
    const ControllerState& controller = VRControllers::get(hand);
    const ReleaseMotion motion{
        .hand_velocity = controller.held_relative_velocity,
        .pawn_velocity = context.pawn->GetVelocity(),
        .tracked = controller.tracking != ControllerTrackingState::NotTracked,
    };
    API::get()->log_warn("[vr_throwable][release_motion] %s hand let go at %.0f units/s relative to the pawn "
        "(held from a peak; newest tick %.0f, world %.0f), pawn %.0f, runtime tracking: %s",
        VRControllers::hand_name(hand), motion.hand_velocity.Magnitude(), controller.raw_relative_velocity.Magnitude(),
        controller.velocity.Magnitude(), motion.pawn_velocity.Magnitude(), VRControllers::tracking_name(controller.tracking));
    return motion;
}

// TryArmExplosive starts FuseTimerHandle, which would make the game throw the item when it runs
// out. On combat difficulty 0 it does not run; clearing it then does nothing.
void VRThrowable::stop_game_fuse(UITEM_HandheldExplosive_Base_C* item) {
    UKismetSystemLibrary::K2_ClearAndInvalidateTimerHandle(item, item->FuseTimerHandle);
    API::get()->log_warn("[vr_throwable][stop_game_fuse] Armed; no countdown in the hand");
}

// The fuse beep's interval goes from its slowest to its fastest as the time since ArmTimestamp
// reaches the projectile's DetonationTimer, and stops after it. Kept at "armed just now", the
// beep stays slow. The thrown projectile takes its fuse from ArmTimestamp (InitializeGrenade),
// so it gets the full DetonationTimer from the throw.
void VRThrowable::keep_hot(const ThrowContext& context, UITEM_HandheldExplosive_Base_C* item) {
    item->ArmTimestamp = play_time(context);
}

void VRThrowable::throw_from_hand(const ThrowContext& context, VRHand hand, const Held& current, const ReleaseMotion& motion) {
    const ThrowRelease release{
        .profile = current.profile,
        .item = current.item,
        .hand = hand,
        .velocity = ThrowableProfiles::launch_velocity(*current.profile, motion.hand_velocity, motion.pawn_velocity),
    };
    state(hand) = {};
    if (current.source == Source::Handler) {
        VROffhandExplosive::throw_item(context, release);
        return;
    }
    keep_hot(context, current.item);
    if (VRThrowableLaunch::throw_item(context, release) != nullptr) {
        VRThrowableLaunch::finish_throw(current.item);
    }
}
