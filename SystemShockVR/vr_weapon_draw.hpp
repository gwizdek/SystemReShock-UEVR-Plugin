#pragma once

#include "SDK/COMP_HackerInventory_classes.hpp"

// Stops the plugin's weapon draws from drawing a handheld consumable that has nothing left.
//
// The plugin draws a weapon with the game's equip toggle (the H input, which runs
// COMP_HackerInventory.ToggleWeaponEquipState): the draw over the shoulder and the draw after
// the MFD closes. With nothing equipped, the toggle equips PreviousEquippedWeapon and does not
// check it. When the last item of an equipped handheld consumable (a grenade, a mine, a battery
// pack) leaves the bag, the game unequips its manager (ITEM_HandheldConsumable_Base
// EVENT_OnConsumableBagChanged), and that manager becomes the previous weapon. A throw by the
// equipped hand first switches to the next weapon, as the game's ThrowExplosive does
// (VRThrowableLaunch::prepare_hands). A throw from the offhand and a drop in the MFD do not, so
// the toggle would draw the empty manager.
class VRWeaponDraw final
{
public:
    // False when the equip toggle would draw an empty handheld consumable. True in every other
    // case, also when a weapon is equipped and the toggle holsters it.
    static bool can_draw(SDK::UCOMP_HackerInventory_C* inventory);

    VRWeaponDraw() = delete;

private:
    static bool is_empty_handheld_consumable(SDK::UITEM_WeaponBase_C* weapon);
};
