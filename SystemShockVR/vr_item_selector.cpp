#include "uevr/API.hpp"

#include "SDK/PAWN_Hacker_Implant_classes.hpp"
#include "SDK/WIDGET_HotbarSlot_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"

#include "vr_item_selector.hpp"
#include "vr_plugin_shared.hpp"
#include "world_ui.hpp"

extern SDK::A_BP_VRBody_C* g_vr_body;

using namespace uevr;

namespace {

// The slots are drawn after DLSS by the world UI layer, in the colours after tonemapping. In the
// scene, exposure and bloom brightened them and their hover highlight; these tints make up for it.
constexpr SDK::FLinearColor kSlotTint{ 1.6f, 1.6f, 1.6f, 1.f };
constexpr SDK::FLinearColor kHoveredSlotTint{ 2.0f, 2.0f, 2.0f, 1.f };

void reset_slot_tints() {
    if (g_vr_body == nullptr) return;
    for (int i = 0; i < 10; i++) {
        WorldUi::set_tint(g_vr_body->ItemSelectorRight()->HotbarSlots()[i], kSlotTint);
    }
}

}

void VRItemSelector::initialize(SDK::UWIDGET_PlayerHUD_C* neural_hud) {
    try {
        API::get()->log_warn("[item_selector][initialize] Initialize HotbarSlots");
        if (g_vr_body == nullptr) {
            API::get()->log_error("[item_selector][initialize] vr_body nullptr");
            return;
        }
        
        // The remembered widget components belonged to the previous VR body, which was destroyed
        // on the level change. Dereferencing them in set_current_quick_slot reads freed memory.
        m_highlighted_widget_component.reset(nullptr);

        // get hotbar slot array defined in BP
        auto hotbar_slots = g_vr_body->ItemSelectorRight()->HotbarSlots();

        // canvas panel slots 
        std::array<SDK::UCanvasPanelSlot*, 10> canvas_panel_slots{};

        for (int i = 0; i < 10; i++) {
            canvas_panel_slots[i] = (SDK::UCanvasPanelSlot*)neural_hud->HotbarSlots[i]->Slot;
            hotbar_slots[i]->SetWidget(neural_hud->HotbarSlots[i]);

            // setup selector's collision channels
            hotbar_slots[i]->SetCollisionResponseToAllChannels(SDK::ECollisionResponse::ECR_Ignore);
            hotbar_slots[i]->SetCollisionResponseToChannel(
                WIDGET_INTERACTION_TRACE_CHANNEL, SDK::ECollisionResponse::ECR_Block
            );

            SDK::FLinearColor color{ 0.1f, 0.1f, 0.1f, 1.0f };
            hotbar_slots[i]->SetTintColorAndOpacity(color);

            neural_hud->HotbarSlots[i]->UpdateHotbarSlot();

            // Drawn after DLSS by the world UI layer, on the player pawn.
            WorldUi::add(hotbar_slots[i], neural_hud->Player);
            WorldUi::set_tint(hotbar_slots[i], kSlotTint);

            set_visibility(false);
        }

        // this will disable collisions
        g_vr_body->ItemSelectorRight()->Hide();

        API::get()->log_warn("[item_selector][initialize] Initialized HotbarSlots");
    }
    catch (...) {
        API::get()->log_error("[vrbody][initialize] Exception");
    }
}

void VRItemSelector::set_hotbar_slot_visibility(int slot, bool visible) {
    g_vr_body->ItemSelectorRight()->HotbarSlots()[slot]->SetVisibility(visible, true);
    g_vr_body->ItemSelectorRight()->HotbarSlots()[slot]->SetHiddenInGame(!visible, true);
}

// highlights selected item
void VRItemSelector::set_current_quick_slot() {
    //API::get()->log_warn("[vrbody][highlight_quick_slot] Begin");
    VRItemSelector::m_highlighted_widget_component.set_value(g_vr_body->WidgetInteractionRight()->GetHoveredWidgetComponent());

    if (VRItemSelector::m_highlighted_widget_component.has_changed()) {
        // highlight current selected slot
        if (VRItemSelector::m_highlighted_widget_component.value != nullptr) {
            auto widget = VRItemSelector::m_highlighted_widget_component.value->GetWidget();
            if (widget != nullptr && widget->IsA(SDK::UWIDGET_HotbarSlot_C::StaticClass())) {
                static_cast<SDK::UWIDGET_HotbarSlot_C*>(widget)->SetIsCurrentQuickSlot(true);
            }
        }

        // remove highlight from previous slot
        if (VRItemSelector::m_highlighted_widget_component.prev_value != nullptr) {
            auto prev_widget = VRItemSelector::m_highlighted_widget_component.prev_value->GetWidget();
            if (prev_widget != nullptr && prev_widget->IsA(SDK::UWIDGET_HotbarSlot_C::StaticClass())) {
                static_cast<SDK::UWIDGET_HotbarSlot_C*>(prev_widget)->SetIsCurrentQuickSlot(false);
            }
        }

        // the widget's own highlight is weak after DLSS, so the hovered slot is also drawn brighter
        WorldUi::set_tint(VRItemSelector::m_highlighted_widget_component.prev_value, kSlotTint);
        WorldUi::set_tint(VRItemSelector::m_highlighted_widget_component.value, kHoveredSlotTint);
    }
    //API::get()->log_warn("[vrbody][highlight_quick_slot] End");
}

// change active hotbar slot
void VRItemSelector::activate_current_quick_slot() {
    if (VRItemSelector::m_highlighted_widget_component.value != nullptr) {
        auto widget = VRItemSelector::m_highlighted_widget_component.value->GetWidget();
        if (widget != nullptr && widget->IsA(SDK::UWIDGET_HotbarSlot_C::StaticClass())) {
            SDK::int32 slot_index;
            static_cast<SDK::UWIDGET_HotbarSlot_C*>(widget)->GetSlotIndex(&slot_index);

            static_cast<SDK::APAWN_Hacker_Implant_C*>(g_vr_body->HackerPawn())->ReceiveInputForHotbarSlotByIndex(
                slot_index + 1, true
            );
        }
    }
    // The next press starts clean; unselect_all_hotbar_slots removes the highlight on press anyway.
    reset_slot_tints();
    m_highlighted_widget_component.reset(nullptr);
}

void VRItemSelector::set_visibility(bool visible) {
    for (int i = 0; i < 10; i++) {
        if (g_vr_body->ItemSelectorRight()->HotbarSlots()[i] != nullptr) {
            g_vr_body->ItemSelectorRight()->HotbarSlots()[i]->SetVisibility(visible, true);
            g_vr_body->ItemSelectorRight()->HotbarSlots()[i]->SetHiddenInGame(!visible, true);
        }
    }
}

void VRItemSelector::unselect_all_hotbar_slots(SDK::UWIDGET_PlayerHUD_C* neural_hud) {
    try {
        for (int i = 0; i < 10; i++) {
            neural_hud->HotbarSlots[i]->SetIsCurrentQuickSlot(false);
        }
        reset_slot_tints();
    }
    catch (...) {
        API::get()->log_error("[vrbody][unselect_all_hotbar_slots] Exception");
    }
}
