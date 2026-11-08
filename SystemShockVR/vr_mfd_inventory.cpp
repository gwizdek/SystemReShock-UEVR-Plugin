#include "uevr/API.hpp"

#include "vr_mfd_inventory.hpp"

using namespace uevr;

// The flag is changed on the tick after the pick-up, before the drop can happen, and restored on
// the tick after the drop, after CreateItemInSlot has read it.
void VRMFDInventory::handle_tick(SDK::UWIDGET_PlayerHUD_C* hud) {
    SDK::UITEM_Base_C* held{ nullptr };
    hud->GetCursorItem(&held);
    if (held == m_held_item) {
        return;
    }
    restore();
    if (held == nullptr) {
        return;
    }
    m_held_item = held;
    m_held_item_auto_equip = held->AutoEquip;
    held->AutoEquip = false;
}

void VRMFDInventory::restore() {
    if (m_held_item != nullptr && SDK::UKismetSystemLibrary::IsValid(m_held_item)) {
        m_held_item->AutoEquip = m_held_item_auto_equip;
    }
    m_held_item = nullptr;
}

void VRMFDInventory::forget() {
    m_held_item = nullptr;
}
