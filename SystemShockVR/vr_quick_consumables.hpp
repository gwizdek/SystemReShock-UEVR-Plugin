#pragma once

#include "BridgeSDK/_ENUM_InteractionSourceType_structs.hpp"
#include "vr_attributes.hpp"
#include "vr_controllers.hpp"
#include "vr_game_context.hpp"

namespace SDK {
class U_BP_InteractionSourceComponent_C;
class U_BP_QuickConsumableSourceComponent_C;
}

// One kind of quick consumable: a medipatch or a battery on the VR body.
struct QuickConsumableKind {
    // For the log.
    const char* name;
    // The Type of its interaction source.
    SDK::E_ENUM_InteractionSourceType type;
    // What the item restores. The use is refused while it is full.
    VRAttribute attribute;
    // The Niagara system that the game's use montage spawns when it consumes the item, or null.
    const wchar_t* use_effect;
};

// Quick consumables: a medipatch on the right upper arm and a battery on the left chest of the
// VR body. A hand snaps to one with the grip. The slots are _BP_QuickConsumableSourceComponent
// sources of the VR body: they find the stack in the inventory, show it, let the hand go when it
// is gone, and use one item (TryUse). Keeping the grip held for kHoldSeconds while snapped uses
// one item, with no equip and no animation, so the other hand keeps its weapon. One quick pulse
// confirms the use. The next use needs the grip released and held again.
//
// The plugin refuses the use when the attribute the item restores is full (kFullFraction): a mod
// Blueprint cannot read the game's attributes. A refused hold gives two weak pulses.
//
// See documentation/pr/quick-consumables.md and quick-consumables-blueprints.md.
class VRQuickConsumables final
{
public:
    static constexpr float kHoldSeconds = 1.0f;
    // At this part of the maximum or more, health or energy counts as full. 98 % is full.
    static constexpr float kFullFraction = 0.97f;

    // Called with every controller input. grip_down is the hand's grip state. Returns true while
    // the grip belongs to a quick use: while the hand is snapped to a quick consumable, and on the
    // frame its grip is released. The caller then skips its grip gestures, but still lets the
    // hand release the source.
    static bool handle_grip(const GameContext& context, VRHand hand, bool grip_down);

    // True while the hand is snapped to a quick consumable.
    static bool is_snapped(const GameContext& context, VRHand hand);

    // Shows the slots in play and hides them outside it (SetQuickConsumablesEnabled), and drops
    // both hands' holds. Called on every game state change.
    static void set_in_play(const GameContext& context, bool in_play);

private:
    static SDK::U_BP_QuickConsumableSourceComponent_C* snapped_source(const GameContext& context, VRHand hand);
    static const QuickConsumableKind* kind_of(SDK::U_BP_InteractionSourceComponent_C* source);
    static void finish_hold(const GameContext& context, VRHand hand, SDK::U_BP_QuickConsumableSourceComponent_C* source, const QuickConsumableKind& kind);
    static bool can_use(const GameContext& context, SDK::U_BP_QuickConsumableSourceComponent_C* source, const QuickConsumableKind& kind);
    static void use(const GameContext& context, VRHand hand, SDK::U_BP_QuickConsumableSourceComponent_C* source, const QuickConsumableKind& kind);
};
