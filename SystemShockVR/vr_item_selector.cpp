#include "uevr/API.hpp"

#include "SDK/PAWN_Hacker_Implant_classes.hpp"
#include "SDK/WIDGET_HotbarSlot_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"

#include "vr_item_selector.hpp"
#include "vr_plugin_shared.hpp"
#include "plugin_utils.hpp"
#include "world_ui.hpp"

extern SDK::A_BP_VRBody_C* g_vr_body;

using namespace uevr;

namespace {

// The slots are drawn after DLSS by the world UI layer, in the colours after tonemapping. In the
// scene, exposure and bloom brightened them and their hover highlight; these tints make up for it.
constexpr SDK::FLinearColor kSlotTint{ 1.6f, 1.6f, 1.6f, 1.f };
constexpr SDK::FLinearColor kHoveredSlotTint{ 2.0f, 2.0f, 2.0f, 1.f };

// The slot widgets are laid out in fixed pixels for the selector components' draw size,
// kSlotLayoutSize. The components draw them at kSlotDrawSize and shrink by the same factor, so their
// size in the world stays the same, and the layout is scaled up to fill the larger render target.
constexpr float kSlotLayoutSize = 160.f;
constexpr float kSlotDrawSize = 480.f;

void apply_slot_resolution(SDK::UWidgetComponent* component) {
    const SDK::FVector2D draw_size = component->GetDrawSize();
    if (draw_size.X == kSlotDrawSize || draw_size.X <= 0.f) return;
    const float factor = kSlotDrawSize / draw_size.X;
    const SDK::FVector scale = component->RelativeScale3D;
    component->SetDrawSize({ kSlotDrawSize, kSlotDrawSize });
    component->SetRelativeScale3D({ scale.X, scale.Y / factor, scale.Z / factor });
}

// The item count is anchored to the bottom-right corner. Scaling from the centre would push it out
// of the slot, so while the layout is scaled it is anchored to the centre, at the same place.
void set_item_count_anchor(SDK::UWIDGET_HotbarSlot_C* widget, bool centre) {
    auto* slot = static_cast<SDK::UCanvasPanelSlot*>(widget->TEXT_ItemCount->Slot);
    if (slot == nullptr || (slot->GetAnchors().Minimum.X == 0.5f) == centre) return;
    const float anchor = centre ? 0.5f : 1.f;
    const float shift = (centre ? 0.5f : -0.5f) * kSlotLayoutSize;
    const SDK::FVector2D position = slot->GetPosition();
    slot->SetAnchors({ { anchor, anchor }, { anchor, anchor } });
    slot->SetPosition({ position.X + shift, position.Y + shift });
}

// The same widgets are also shown in the game's HUD and inventory, which lay them out at their own
// size, so the layout is scaled only while the selector shows them.
void set_slot_layout_scaled(SDK::UWidgetComponent* component, bool scaled) {
    SDK::UUserWidget* user_widget = component->GetWidget();
    if (user_widget == nullptr || !PluginUtils::is_a<SDK::UWIDGET_HotbarSlot_C>(user_widget)) return;
    auto* widget = static_cast<SDK::UWIDGET_HotbarSlot_C*>(user_widget);
    if (widget->WidgetTree == nullptr || widget->WidgetTree->RootWidget == nullptr) return;
    const float scale = scaled ? kSlotDrawSize / kSlotLayoutSize : 1.f;
    widget->WidgetTree->RootWidget->SetRenderTransformPivot({ 0.5f, 0.5f });
    widget->WidgetTree->RootWidget->SetRenderScale({ scale, scale });
    set_item_count_anchor(widget, scaled);
}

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
            apply_slot_resolution(hotbar_slots[i]);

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
            set_slot_layout_scaled(g_vr_body->ItemSelectorRight()->HotbarSlots()[i], visible);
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
