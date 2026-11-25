#pragma once

#include "vr_controllers.hpp"
#include "vr_game_context.hpp"

namespace SDK {
class U_BP_InteractionSourceComponent_C;
class UITEM_ConsumableBase_C;
}

// One kind of quick consumable: a medipatch or a battery pack on the VR body.
struct QuickConsumableKind {
    // For the log.
    const char* name;
    // The component tag of its interaction source on the VR body.
    const wchar_t* source_tag;
    // The exact class of its inventory item. Not a parent class: ITEM_ICadBattery is a child of
    // ITEM_BatteryPack and must not be used as a battery pack.
    const char* item_class;
};

// Quick consumables: a medipatch on the right upper arm and a battery pack on the left chest of
// the VR body. A hand snaps to one with the grip, like to a weapon's handguard: the VR body's
// interaction source (_BP_InteractionSourceComponent) does that in Blueprint. Holding the trigger
// of the snapped hand for kHoldSeconds then uses one item, with no equip and no animation, so
// the other hand keeps its weapon.
//
// The plugin recognises a source by its component tag (QuickConsumableKind::source_tag). The use
// is the item's own UseConsumable, the last step of the game's use: the effect, the sound, the
// achievement and one item out of the bag.
//
// See documentation/pr/quick-consumables.md.
class VRQuickConsumables final
{
public:
    static constexpr float kHoldSeconds = 1.0f;

    // Called with every controller input. trigger_down is the hand's trigger state. Returns true
    // while the hand is snapped to a quick consumable: the trigger then belongs to the quick use,
    // and the caller keeps it from the game and from the other trigger actions.
    static bool handle_trigger(const GameContext& context, VRHand hand, bool trigger_down);

    // Drops both hands' holds. Called on every game state change.
    static void reset();

private:
    static const QuickConsumableKind* snapped_kind(const GameContext& context, VRHand hand);
    static const QuickConsumableKind* kind_of(SDK::U_BP_InteractionSourceComponent_C* source);
    static SDK::UITEM_ConsumableBase_C* find_stack(const GameContext& context, const QuickConsumableKind& kind);
    static void use(const GameContext& context, VRHand hand, const QuickConsumableKind& kind);
    static bool use_stack(const GameContext& context, SDK::UITEM_ConsumableBase_C* stack);
    static void let_go_when_empty(const GameContext& context, VRHand hand, const QuickConsumableKind& kind);
    static void pulse(VRHand hand, float duration, float amplitude);
};
