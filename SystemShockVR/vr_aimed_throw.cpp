#include "vr_aimed_throw.hpp"

#include "SDK/PAWN_Hacker_Simple_classes.hpp"
#include "SDK/COMP_HackerInventory_classes.hpp"
#include "SDK/ITEM_HandheldExplosive_Base_classes.hpp"
#include "SDK/WEAPON_GrenadeManager_classes.hpp"
#include "SDK/WEAPON_ProximityMineManager_classes.hpp"
#include "SDK/ITEM_ExplosiveBase_classes.hpp"
#include "SDK/StreamingSaveGameSystem_classes.hpp"
#include "SDK/HeadMountedDisplay_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"
#include "BridgeSDK/_BP_HandInteractionComponent_classes.hpp"

#include "uevr/API.hpp"
#include "plugin_utils.hpp"
#include "vr_throwable_profiles.hpp"
#include "vr_throwable.hpp"
#include "vr_offhand_explosive.hpp"

using namespace SDK;
using namespace uevr;

UITEM_HandheldExplosive_Base_C* VRAimedThrow::s_waiting_item{ nullptr };
float VRAimedThrow::s_waiting_since{ 0.f };
bool VRAimedThrow::s_montage_seen{ false };
UITEM_HandheldExplosive_Base_C* VRAimedThrow::s_hot_item{ nullptr };

namespace {

// The throw montage lasts about a second. When it never ends, for example because the action
// was replaced, the hand still draws the next item after this.
constexpr float kMontageTimeout = 3.f;

// After the plugin's throw the game often queues no montage at all. When none has started by
// then, the next item is drawn at once.
constexpr float kMontageStartTimeout = 0.5f;

float play_time(const ThrowContext& context) {
    return UStreamingSaveGameFunctionLibrary::GetPlayTimeInSeconds(context.world);
}

} // namespace

void VRAimedThrow::handle_trigger(const ThrowContext& context, VRHand hand, bool pressed, bool released) {
    try {
        if (pressed) {
            arm_handler_explosive(context, hand);
        }
        if (!released) {
            return;
        }
        const std::optional<HotExplosive> explosive = hot_explosive(context, hand);
        // An equipped item thrown a moment ago still waits for its montage.
        if (explosive && (explosive->from_handler || s_waiting_item == nullptr)) {
            throw_explosive(context, *explosive);
        }
    }
    catch (...) {
        API::get()->log_error("[vr_aimed_throw][handle_trigger] Exception");
    }
}

void VRAimedThrow::handle_tick(const ThrowContext& context) {
    try {
        if (s_waiting_item != nullptr) {
            finish_when_montage_ends(context);
            return;
        }
        const std::optional<HotExplosive> explosive = hot_equipped_explosive(context);
        if (!explosive) {
            s_hot_item = nullptr;
            return;
        }
        keep_hot(context, *explosive);
        if (is_throwing(explosive->item)) {
            throw_explosive(context, *explosive);
        }
    }
    catch (...) {
        API::get()->log_error("[vr_aimed_throw][handle_tick] Exception");
    }
}

void VRAimedThrow::reset() {
    s_waiting_item = nullptr;
    s_hot_item = nullptr;
}

void VRAimedThrow::keep_hot(const ThrowContext& context, const HotExplosive& explosive) {
    if (s_hot_item != explosive.item) {
        VRThrowable::stop_game_fuse(explosive.item);
        s_hot_item = explosive.item;
    }
    VRThrowable::keep_hot(context, explosive.item);
}

std::optional<VRAimedThrow::Launch> VRAimedThrow::hot_launch(const ThrowContext& context, VRHand hand) {
    const std::optional<HotExplosive> explosive = hot_explosive(context, hand);
    return explosive ? launch(context, *explosive) : std::nullopt;
}

// The profile the aimed throw uses for the equipped weapon: a grenade's while the physical
// grenade throw is off, a proximity mine's while the physical mine throw is off.
const ThrowableProfile* VRAimedThrow::aimed_profile(const UITEM_WeaponBase_C* weapon) {
    if (PluginUtils::is_a<UWEAPON_GrenadeManager_C>(weapon)) {
        return ThrowableProfiles::physical_grenade_throw() ? nullptr : &ThrowableProfiles::grenade();
    }
    if (PluginUtils::is_a<UWEAPON_ProximityMineManager_C>(weapon)) {
        return ThrowableProfiles::physical_mine_throw() ? nullptr : &ThrowableProfiles::proximity_mine();
    }
    return nullptr;
}

// The handler's explosive comes first: a hand that holds one cannot hold the equipped item.
std::optional<VRAimedThrow::HotExplosive> VRAimedThrow::hot_explosive(const ThrowContext& context, VRHand hand) {
    if (std::optional<HotExplosive> held = hot_handler_explosive(context, hand)) {
        return held;
    }
    std::optional<HotExplosive> equipped = hot_equipped_explosive(context);
    return equipped && equipped->hand == hand ? equipped : std::nullopt;
}

// The explosive of the hand's explosives handler while the aimed throw is on for it and the
// handler armed it. The stack the game would consume next gives the item that would be thrown.
std::optional<VRAimedThrow::HotExplosive> VRAimedThrow::hot_handler_explosive(const ThrowContext& context, VRHand hand) {
    UITEM_HandheldExplosive_Base_C* item = VROffhandExplosive::held(context, hand);
    const ThrowableProfile* profile = aimed_profile(item);
    if (profile == nullptr || !VROffhandExplosive::is_armed(context, hand)) {
        return std::nullopt;
    }
    UITEM_ConsumableBase_C* stack = nullptr;
    item->GetBestSlottedItemToConsume(&stack);
    if (!PluginUtils::is_a<UITEM_ExplosiveBase_C>(stack)) {
        return std::nullopt;
    }
    return HotExplosive{ .item = item, .armed = static_cast<UITEM_ExplosiveBase_C*>(stack), .profile = profile,
        .hand = hand, .from_handler = true };
}

// The trigger press arms the handler's explosive while the aimed throw is on for it; holding
// the trigger then shows the path, and the release throws.
void VRAimedThrow::arm_handler_explosive(const ThrowContext& context, VRHand hand) {
    UITEM_HandheldExplosive_Base_C* item = VROffhandExplosive::held(context, hand);
    if (aimed_profile(item) != nullptr && !VROffhandExplosive::is_armed(context, hand)) {
        VROffhandExplosive::set_armed(context, hand, true);
    }
}

// The equipped grenade or mine while the aimed throw is on for it and the trigger armed it.
std::optional<VRAimedThrow::HotExplosive> VRAimedThrow::hot_equipped_explosive(const ThrowContext& context) {
    if (context.vr_body == nullptr || context.pawn == nullptr) {
        return std::nullopt;
    }
    UCOMP_HackerInventory_C* inventory = context.pawn->COMP_HackerInventory;
    UITEM_WeaponBase_C* weapon = inventory != nullptr ? inventory->CurrentEquippedWeapon : nullptr;
    const ThrowableProfile* profile = aimed_profile(weapon);
    if (profile == nullptr) {
        return std::nullopt;
    }
    auto* item = static_cast<UITEM_HandheldExplosive_Base_C*>(weapon);
    if (item->ArmTimestamp <= 0.f) {
        return std::nullopt;
    }
    UITEM_ExplosiveBase_C* armed = nullptr;
    item->GetArmedExplosiveItem(&armed);
    if (armed == nullptr) {
        return std::nullopt;
    }
    return HotExplosive{ .item = item, .armed = armed, .profile = profile, .hand = holding_hand(context, item) };
}

// The hand whose hand interaction holds the item. The anim Blueprints of the grenades and the
// mine put it in the right hand.
VRHand VRAimedThrow::holding_hand(const ThrowContext& context, const UITEM_HandheldExplosive_Base_C* item) {
    U_BP_HandInteractionComponent_C* left = context.vr_body->HandInteractionLeft();
    const bool in_left = left != nullptr && left->WeaponRef() == item;
    return in_left ? VRHand::Left : VRHand::Right;
}

// From the hand, along the hand's motion controller at ThrowSpeed.
std::optional<VRAimedThrow::Launch> VRAimedThrow::launch(const ThrowContext& context, const HotExplosive& explosive) {
    USceneComponent* controller = VRControllers::component(context.vr_body, explosive.hand);
    const std::optional<FVector> start = VRThrowableLaunch::hand_spawn_location(context, explosive.hand);
    if (controller == nullptr || !start) {
        return std::nullopt;
    }
    const FVector forward = controller->GetForwardVector();
    const FVector velocity = forward * explosive.armed->ThrowSpeed;
    const auto gravity_z = explosive.profile->path_gravity_z;
    return Launch{ .start = *start, .velocity = velocity, .gravity_z = gravity_z != nullptr ? gravity_z(velocity) : 0.f };
}

// True while the throw or toss montage is the pawn's current action.
bool VRAimedThrow::is_throwing(UITEM_HandheldExplosive_Base_C* item) {
    bool throwing = false;
    item->IsThrowingExplosive(&throwing);
    return throwing;
}

void VRAimedThrow::throw_explosive(const ThrowContext& context, const HotExplosive& explosive) {
    const std::optional<Launch> aimed = launch(context, explosive);
    if (!aimed) {
        API::get()->log_error("[vr_aimed_throw][throw_explosive] No motion controller for the %s hand", VRControllers::hand_name(explosive.hand));
        return;
    }
    const ThrowRelease release{
        .profile = explosive.profile,
        .item = explosive.item,
        .hand = explosive.hand,
        .velocity = aimed->velocity,
    };
    if (explosive.from_handler) {
        VROffhandExplosive::throw_item(context, release);
        return;
    }
    if (VRThrowableLaunch::throw_item(context, release) == nullptr) {
        return;
    }
    s_waiting_item = explosive.item;
    s_waiting_since = play_time(context);
    s_montage_seen = false;
}

// After the release the game may queue the toss montage; the next item is drawn once it ran,
// or at once when none started.
void VRAimedThrow::finish_when_montage_ends(const ThrowContext& context) {
    const float waited = play_time(context) - s_waiting_since;
    const bool timed_out = waited > kMontageTimeout;
    if (is_throwing(s_waiting_item)) {
        s_montage_seen = true;
        if (!timed_out) {
            return;
        }
    }
    else if (!s_montage_seen && waited <= kMontageStartTimeout) {
        return;
    }
    if (timed_out) {
        API::get()->log_warn("[vr_aimed_throw][finish_when_montage_ends] The throw montage did not end; finishing the throw");
    }
    UITEM_HandheldExplosive_Base_C* item = s_waiting_item;
    s_waiting_item = nullptr;
    VRThrowableLaunch::finish_throw(item);
}
