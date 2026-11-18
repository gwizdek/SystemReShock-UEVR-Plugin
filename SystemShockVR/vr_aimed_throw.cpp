#include "vr_aimed_throw.hpp"

#include "SDK/PAWN_Hacker_Simple_classes.hpp"
#include "SDK/COMP_HackerInventory_classes.hpp"
#include "SDK/ITEM_HandheldExplosive_Base_classes.hpp"
#include "SDK/WEAPON_GrenadeManager_classes.hpp"
#include "SDK/ITEM_ExplosiveBase_classes.hpp"
#include "SDK/StreamingSaveGameSystem_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"
#include "BridgeSDK/_BP_HandInteractionComponent_classes.hpp"

#include "uevr/API.hpp"
#include "plugin_utils.hpp"
#include "vr_throwable_profiles.hpp"
#include "vr_throwable.hpp"

using namespace SDK;
using namespace uevr;

UITEM_HandheldExplosive_Base_C* VRAimedThrow::s_waiting_item{ nullptr };
float VRAimedThrow::s_waiting_since{ 0.f };
bool VRAimedThrow::s_montage_seen{ false };
UITEM_HandheldExplosive_Base_C* VRAimedThrow::s_hot_item{ nullptr };

namespace {

// The throw montage lasts about a second. When it never ends, for example because the action
// was replaced, the hand still draws the next grenade after this.
constexpr float kMontageTimeout = 3.f;

// After the plugin's throw the game often queues no montage at all. When none has started by
// then, the next grenade is drawn at once.
constexpr float kMontageStartTimeout = 0.5f;

float play_time(const ThrowContext& context) {
    return UStreamingSaveGameFunctionLibrary::GetPlayTimeInSeconds(context.world);
}

} // namespace

void VRAimedThrow::handle_trigger_release(const ThrowContext& context) {
    try {
        if (s_waiting_item != nullptr) {
            return;
        }
        if (const std::optional<HotGrenade> grenade = hot_grenade(context)) {
            throw_grenade(context, *grenade);
        }
    }
    catch (...) {
        API::get()->log_error("[vr_aimed_throw][handle_trigger_release] Exception");
    }
}

void VRAimedThrow::handle_tick(const ThrowContext& context) {
    try {
        if (s_waiting_item != nullptr) {
            finish_when_montage_ends(context);
            return;
        }
        const std::optional<HotGrenade> grenade = hot_grenade(context);
        if (!grenade) {
            s_hot_item = nullptr;
            return;
        }
        keep_hot(context, *grenade);
        if (is_throwing(grenade->item)) {
            throw_grenade(context, *grenade);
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

void VRAimedThrow::keep_hot(const ThrowContext& context, const HotGrenade& grenade) {
    if (s_hot_item != grenade.item) {
        VRThrowable::stop_game_fuse(grenade.item);
        s_hot_item = grenade.item;
    }
    VRThrowable::keep_hot(context, grenade.item);
}

std::optional<VRAimedThrow::Launch> VRAimedThrow::hot_grenade_launch(const ThrowContext& context) {
    const std::optional<HotGrenade> grenade = hot_grenade(context);
    return grenade ? launch(context, *grenade) : std::nullopt;
}

// The equipped grenade while the physical grenade throw is off and the trigger armed it.
std::optional<VRAimedThrow::HotGrenade> VRAimedThrow::hot_grenade(const ThrowContext& context) {
    if (context.vr_body == nullptr || context.pawn == nullptr || ThrowableProfiles::physical_grenade_throw()) {
        return std::nullopt;
    }
    UCOMP_HackerInventory_C* inventory = context.pawn->COMP_HackerInventory;
    UITEM_WeaponBase_C* weapon = inventory != nullptr ? inventory->CurrentEquippedWeapon : nullptr;
    if (!PluginUtils::is_a<UWEAPON_GrenadeManager_C>(weapon)) {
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
    return HotGrenade{ .item = item, .armed = armed, .hand = holding_hand(context, item) };
}

// The hand whose hand interaction holds the item. The grenade's anim Blueprint puts it in the
// right hand.
VRHand VRAimedThrow::holding_hand(const ThrowContext& context, const UITEM_HandheldExplosive_Base_C* item) {
    U_BP_HandInteractionComponent_C* left = context.vr_body->HandInteractionLeft();
    const bool in_left = left != nullptr && left->WeaponRef() == item;
    return in_left ? VRHand::Left : VRHand::Right;
}

// From the hand, along PlayerCamera at ThrowSpeed. The mod attaches PlayerCamera to the right
// hand, so this is where the hand points.
std::optional<VRAimedThrow::Launch> VRAimedThrow::launch(const ThrowContext& context, const HotGrenade& grenade) {
    const std::optional<FVector> start = VRThrowableLaunch::hand_spawn_location(context, grenade.hand);
    if (!start) {
        return std::nullopt;
    }
    const FVector forward = context.pawn->PlayerCamera->GetForwardVector();
    return Launch{ .start = *start, .velocity = forward * grenade.armed->ThrowSpeed };
}

// True while the throw or toss montage is the pawn's current action.
bool VRAimedThrow::is_throwing(UITEM_HandheldExplosive_Base_C* item) {
    bool throwing = false;
    item->IsThrowingExplosive(&throwing);
    return throwing;
}

void VRAimedThrow::throw_grenade(const ThrowContext& context, const HotGrenade& grenade) {
    const std::optional<Launch> aimed = launch(context, grenade);
    if (!aimed) {
        API::get()->log_error("[vr_aimed_throw][throw_grenade] No motion controller for the %s hand", VRControllers::hand_name(grenade.hand));
        return;
    }
    const ThrowRelease release{
        .profile = &ThrowableProfiles::grenade(),
        .item = grenade.item,
        .hand = grenade.hand,
        .velocity = aimed->velocity,
    };
    if (VRThrowableLaunch::throw_item(context, release) == nullptr) {
        return;
    }
    s_waiting_item = grenade.item;
    s_waiting_since = play_time(context);
    s_montage_seen = false;
}

// After the release the game may queue the toss montage; the next grenade is drawn once it ran,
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
