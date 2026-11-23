#include "vr_weapon_draw.hpp"

#include "SDK/ITEM_HandheldConsumable_Base_classes.hpp"

#include "uevr/API.hpp"
#include "plugin_utils.hpp"

using namespace SDK;
using namespace uevr;

bool VRWeaponDraw::can_draw(UCOMP_HackerInventory_C* inventory) {
    if (inventory == nullptr || UKismetSystemLibrary::IsValid(inventory->CurrentEquippedWeapon)) {
        return true;
    }
    UITEM_WeaponBase_C* previous = inventory->PreviousEquippedWeapon;
    if (!UKismetSystemLibrary::IsValid(previous) || !is_empty_handheld_consumable(previous)) {
        return true;
    }
    API::get()->log_warn("[vr_weapon_draw][can_draw] Not drawing %s: none left", previous->GetName().c_str());
    return false;
}

// Empty by the count EVENT_OnConsumableBagChanged unequips at: items in the overflow bag do not
// count.
bool VRWeaponDraw::is_empty_handheld_consumable(UITEM_WeaponBase_C* weapon) {
    if (!PluginUtils::is_a<UITEM_HandheldConsumable_Base_C>(weapon)) {
        return false;
    }
    const auto* consumable = static_cast<UITEM_HandheldConsumable_Base_C*>(weapon);
    return consumable->TotalConsumableCount - consumable->OverflowConsumableItemCount <= 0;
}
