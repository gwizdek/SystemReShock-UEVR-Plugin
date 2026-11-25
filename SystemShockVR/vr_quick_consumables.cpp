#include "vr_quick_consumables.hpp"

#include <chrono>
#include <vector>

#include "SDK/PAWN_Hacker_Simple_classes.hpp"
#include "SDK/COMP_HackerInventory_classes.hpp"
#include "SDK/InventoryBag_classes.hpp"
#include "SDK/ITEM_ConsumableBase_classes.hpp"
#include "SDK/ITEM_ConsumableBase_parameters.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"
#include "BridgeSDK/_BP_HandInteractionComponent_classes.hpp"
#include "BridgeSDK/_BP_InteractionSourceComponent_classes.hpp"

#include "uevr/API.hpp"
#include "plugin_utils.hpp"
#include "virtual_call.hpp"

using namespace SDK;
using namespace uevr;

namespace {

using Clock = std::chrono::steady_clock;

const QuickConsumableKind kKinds[] = {
    { .name = "medipatch", .source_tag = L"QuickMedipatch", .item_class = "PATCH_Medipatch_C" },
    { .name = "battery pack", .source_tag = L"QuickBattery", .item_class = "ITEM_BatteryPack_C" },
};

// What one hand does with its trigger while it is snapped to a quick consumable.
struct HoldState {
    const QuickConsumableKind* kind{ nullptr };
    Clock::time_point start{};
    bool counting{ false };
    // This press has used an item. The next use needs a new trigger press.
    bool used{ false };
};

HoldState g_holds[2]{};

HoldState& hold(VRHand hand) {
    return g_holds[hand == VRHand::Left ? 0 : 1];
}

float seconds_since(Clock::time_point start) {
    return std::chrono::duration<float>(Clock::now() - start).count();
}

std::vector<FName> make_tag_names() {
    std::vector<FName> names;
    for (const QuickConsumableKind& kind : kKinds) {
        names.push_back(UKismetStringLibrary::Conv_StringToName(kind.source_tag));
    }
    return names;
}

// FNames of the source tags, in the order of kKinds. Made on the first use, in game.
const std::vector<FName>& tag_names() {
    static const std::vector<FName> names = make_tag_names();
    return names;
}

// The first stack of the kind in a bag. Items in the overflow bag are not counted, as the
// game's handheld consumables do not count them either.
UITEM_ConsumableBase_C* first_stack_in_bag(UInventoryBag_C* bag, const QuickConsumableKind& kind) {
    if (!UKismetSystemLibrary::IsValid(bag)) {
        return nullptr;
    }
    bool overflow = false;
    bag->IsOverflowBag(&overflow);
    if (overflow) {
        return nullptr;
    }
    for (int32 i = 0; i < bag->ItemSlots.Num(); i++) {
        UITEM_Base_C* item = bag->ItemSlots[i];
        if (item != nullptr && item->Count > 0 && PluginUtils::is_class_named(item, kind.item_class)) {
            return static_cast<UITEM_ConsumableBase_C*>(item);
        }
    }
    return nullptr;
}

} // namespace

bool VRQuickConsumables::handle_trigger(const GameContext& context, VRHand hand, bool trigger_down) {
    HoldState& state = hold(hand);
    const QuickConsumableKind* kind = snapped_kind(context, hand);
    if (kind == nullptr) {
        state = {};
        return false;
    }
    if (!trigger_down || state.kind != kind) {
        state = { .kind = kind };
    }
    if (!trigger_down || state.used) {
        return true;
    }
    if (!state.counting) {
        state.counting = true;
        state.start = Clock::now();
        pulse(hand, 0.05f, 0.3f);
        return true;
    }
    if (seconds_since(state.start) >= kHoldSeconds) {
        state.counting = false;
        state.used = true;
        use(context, hand, *kind);
    }
    return true;
}

void VRQuickConsumables::reset() {
    g_holds[0] = {};
    g_holds[1] = {};
}

const QuickConsumableKind* VRQuickConsumables::snapped_kind(const GameContext& context, VRHand hand) {
    U_BP_HandInteractionComponent_C* interaction = get_hand_interaction(context, hand);
    if (interaction == nullptr || !interaction->IsSnappedToInteractionSource()) {
        return nullptr;
    }
    U_BP_InteractionSourceComponent_C* source = interaction->ActiveInteractionSource();
    if (!UKismetSystemLibrary::IsValid(source)) {
        return nullptr;
    }
    return kind_of(source);
}

const QuickConsumableKind* VRQuickConsumables::kind_of(U_BP_InteractionSourceComponent_C* source) {
    const std::vector<FName>& tags = tag_names();
    for (std::size_t i = 0; i < tags.size(); i++) {
        if (source->ComponentHasTag(tags[i])) {
            return &kKinds[i];
        }
    }
    return nullptr;
}

UITEM_ConsumableBase_C* VRQuickConsumables::find_stack(const GameContext& context, const QuickConsumableKind& kind) {
    if (context.pawn == nullptr || !UKismetSystemLibrary::IsValid(context.pawn->COMP_HackerInventory)) {
        return nullptr;
    }
    TArray<UInventoryBag_C*>& bags = context.pawn->COMP_HackerInventory->Bags;
    for (int32 i = 0; i < bags.Num(); i++) {
        if (UITEM_ConsumableBase_C* stack = first_stack_in_bag(bags[i], kind)) {
            return stack;
        }
    }
    return nullptr;
}

void VRQuickConsumables::use(const GameContext& context, VRHand hand, const QuickConsumableKind& kind) {
    UITEM_ConsumableBase_C* stack = find_stack(context, kind);
    if (stack == nullptr) {
        API::get()->log_warn("[vr_quick_consumables][use] No %s left for the %s hand",
            kind.name, VRControllers::hand_name(hand));
        let_go_when_empty(context, hand, kind);
        return;
    }
    const int32 before = stack->Count;
    if (!use_stack(context, stack)) {
        return;
    }
    pulse(hand, 0.15f, 1.0f);
    API::get()->log_warn("[vr_quick_consumables][use] %s hand used a %s (stack %d -> %d)",
        VRControllers::hand_name(hand), kind.name, before, stack->Count);
    let_go_when_empty(context, hand, kind);
}

// The item's own UseConsumable, through VirtualCall: PATCH_Medipatch and ITEM_BatteryPack
// override it with their effect and call the parent, which plays the sound and removes one item.
// The game checks IsEquipmentDisabled before it plays a use montage; the quick use does the same.
bool VRQuickConsumables::use_stack(const GameContext& context, UITEM_ConsumableBase_C* stack) {
    bool disabled = false;
    context.pawn->COMP_HackerInventory->IsEquipmentDisabled(&disabled);
    if (disabled) {
        API::get()->log_warn("[vr_quick_consumables][use_stack] Equipment is disabled, no use");
        return false;
    }
    Params::ITEM_ConsumableBase_C_UseConsumable params{};
    params.Character = context.pawn;
    if (!VirtualCall::call(stack, "UseConsumable", params)) {
        API::get()->log_error("[vr_quick_consumables][use_stack] %s has no UseConsumable", stack->GetName().c_str());
        return false;
    }
    return true;
}

// With nothing of the kind left, the VR body disables the source and hides its mesh; the hand
// lets go, so it does not stay snapped to an empty place.
void VRQuickConsumables::let_go_when_empty(const GameContext& context, VRHand hand, const QuickConsumableKind& kind) {
    if (find_stack(context, kind) != nullptr) {
        return;
    }
    if (U_BP_HandInteractionComponent_C* interaction = get_hand_interaction(context, hand)) {
        interaction->TryRelease();
        API::get()->log_warn("[vr_quick_consumables][let_go_when_empty] Last %s used, %s hand lets go",
            kind.name, VRControllers::hand_name(hand));
    }
}

void VRQuickConsumables::pulse(VRHand hand, float duration, float amplitude) {
    const UEVR_VRData* vr = API::get()->param()->vr;
    UEVR_InputSourceHandle source = hand == VRHand::Left ? vr->get_left_joystick_source() : vr->get_right_joystick_source();
    vr->trigger_haptic_vibration(0.0f, duration, 1.0f, amplitude, source);
}
