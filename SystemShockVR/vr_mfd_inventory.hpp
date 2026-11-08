#pragma once
#include "SDK/WIDGET_PlayerHUD_classes.hpp"
#include "SDK/ITEM_Base_classes.hpp"

// Stops the MFD from equipping a weapon that is only moved inside the inventory.
//
// The game equips an item when it lands in a bag slot while no weapon is equipped:
// InventoryBag.CreateItemInSlot calls ITEM_Base.ShouldAutoEquip (the item's AutoEquip or
// ForceEquip flag, true for weapons) and then SetEquipSlotActive, which the inventory refuses only
// while a weapon is equipped. Dropping an item in the MFD puts it into a slot again, so an
// empty-handed player got the weapon drawn into the VR hand. While an item is held on the MFD
// cursor its AutoEquip flag is off; it is put back once the item is no longer held. Picking up
// a weapon in the world still equips it, as the game intends.
class VRMFDInventory final
{
public:
    // Call every tick while the MFD is open.
    static void handle_tick(SDK::UWIDGET_PlayerHUD_C* hud);
    // Puts the held item's flag back, for example when the MFD closes.
    static void restore();
    // Drops the remembered item without touching it, when its level goes away.
    static void forget();

    VRMFDInventory() = delete;

private:
    static inline SDK::UITEM_Base_C* m_held_item{ nullptr };
    static inline bool m_held_item_auto_equip{ false };
};
