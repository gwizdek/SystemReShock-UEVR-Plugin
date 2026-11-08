#include <algorithm>

#include "uevr/API.hpp"

#include "SDK/SystemReShock_classes.hpp"
#include "SDK/PAWN_Hacker_Simple_classes.hpp"
#include "SDK/WIDGET_MediaPanel_classes.hpp"
#include "SDK/WIDGET_MediaReaderPanel_classes.hpp"

#include "BridgeSDK/_BP_VRBody_classes.hpp"
#include "BridgeSDK/_BP_MFDMaskComponent_classes.hpp"

#include "vr_mfd_pointer.hpp"

extern SDK::A_BP_VRBody_C* g_vr_body;

using namespace uevr;

// The MFD mask is a widget component as large as the viewport, placed where the UEVR UI layer
// shows the HUD, so its 2D hit location is the viewport pixel the hand points at. The camera
// panel takes desktop coordinates. ScreenToWidgetAbsolute converts with the game viewport's
// own geometry, so the window position, the window mode, the monitor and the DPI scale need
// no code here. bIncludeWindowPosition = false gives desktop coordinates; true would give
// coordinates relative to the window.
void VRMFDPointer::move_to_hand(SDK::UWIDGET_PlayerHUD_C* hud, SDK::APawn* pawn) {
    auto* interaction = g_vr_body->WidgetInteractionRight();
    auto* hovered = interaction->HoveredWidgetComponent;
    if (hovered == nullptr || static_cast<void*>(hovered) != static_cast<void*>(g_vr_body->MFDMaskComponent())) {
        return;
    }
    SDK::FVector2D desktop{};
    SDK::USlateBlueprintLibrary::ScreenToWidgetAbsolute(pawn, interaction->Get2DHitLocation(), &desktop, false);
    // Before the move: the panel sends the enter events from inside SetVirtualMouseScreenLocation.
    mark_cursor_moved(pawn, desktop);
    hud->PANEL_Camera->SetVirtualMouseScreenLocation(desktop);
}

// In gamepad mode some MFD widgets react to the pointer only while the gamepad has moved it in
// the last second: WIDGET_MediaListElement and WIDGET_MediaCategoryListElement check
// PAWN_Hacker_Simple::HasGamepadMovedCursorRecently before they take the hover. The game sets
// the timestamp in UpdateGamepadCursor when the stick moves the cursor; a hand movement counts
// the same.
void VRMFDPointer::mark_cursor_moved(SDK::APawn* pawn, const SDK::FVector2D& desktop) {
    const float dx = desktop.X - m_last_pointer.X;
    const float dy = desktop.Y - m_last_pointer.Y;
    if (dx * dx + dy * dy < MOVED_PX * MOVED_PX) {
        return;
    }
    m_last_pointer = desktop;
    static_cast<SDK::APAWN_Hacker_Simple_C*>(pawn)->GamepadCursorMoveTimestamp = SDK::UGameplayStatics::GetRealTimeSeconds(pawn);
}

void VRMFDPointer::set_button(SDK::UWIDGET_PlayerHUD_C* hud, Button button, bool down) {
    bool& is_down = button_state(button);
    if (is_down == down) {
        return;
    }
    is_down = down;
    if (down) {
        hud->PANEL_Camera->VirtualMouseButtonDown(mouse_key(button));
    }
    else {
        hud->PANEL_Camera->VirtualMouseButtonUp(mouse_key(button));
    }
}

void VRMFDPointer::release_buttons(SDK::UWIDGET_PlayerHUD_C* hud) {
    m_left_down = false;
    m_right_down = false;
    m_scroll_direction = 0;
    hud->PANEL_Camera->ResetMouseStates();
}

void VRMFDPointer::scroll(SDK::UWIDGET_PlayerHUD_C* hud, SDK::APawn* pawn, int direction) {
    if (direction == 0) {
        m_scroll_direction = 0;
        return;
    }
    if (!is_scroll_step_due(direction)) {
        return;
    }
    float repeat_s = scroll_step(hud, pawn, direction);
    m_next_scroll_step = std::chrono::steady_clock::now()
        + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<float>(repeat_s));
}

SDK::FKey VRMFDPointer::mouse_key(Button button) {
    static const SDK::FName left = SDK::UKismetStringLibrary::Conv_StringToName(L"LeftMouseButton");
    static const SDK::FName right = SDK::UKismetStringLibrary::Conv_StringToName(L"RightMouseButton");
    return SDK::FKey{ .KeyName = button == Button::Left ? left : right };
}

bool& VRMFDPointer::button_state(Button button) {
    return button == Button::Left ? m_left_down : m_right_down;
}

// A new direction steps at once, like the first notch of a wheel; a held one repeats.
bool VRMFDPointer::is_scroll_step_due(int direction) {
    if (direction != m_scroll_direction) {
        m_scroll_direction = direction;
        return true;
    }
    return std::chrono::steady_clock::now() >= m_next_scroll_step;
}

// The game's own wheel input only zooms the map (PAWN_Hacker_Simple::HandleZoom). The media
// tab's scroll boxes get the wheel from Slate, which the virtual mouse does not send, so they
// are scrolled directly: the open log while one is shown, otherwise the media list.
// The tab panels report IsVisible() true on every tab, so the open tab is read from
// CurrentMFDTab, as WIDGET_PlayerHUD::InvokeNavManager does.
float VRMFDPointer::scroll_step(SDK::UWIDGET_PlayerHUD_C* hud, SDK::APawn* pawn, int direction) {
    auto* media = hud->WIDGET_MediaPanel;
    if (hud->CurrentMFDTab == MEDIA_TAB && media != nullptr) {
        auto* reader = media->WIDGET_MediaReaderPanel;
        scroll_box(media->IsShowingPreview && reader != nullptr ? reader->VSCROLL_MediaPreview : media->VSCROLL_MediaSelection, direction);
        return SCROLL_REPEAT_S;
    }
    if (hud->CurrentMFDTab == MAP_TAB) {
        static_cast<SDK::APAWN_Hacker_Simple_C*>(pawn)->HandleZoom(static_cast<float>(direction));
        return ZOOM_REPEAT_S;
    }
    return 0.f;
}

// Up shows earlier content, the same as a wheel turned up.
void VRMFDPointer::scroll_box(SDK::UScrollBox* box, int direction) {
    if (box == nullptr) {
        return;
    }
    float offset = box->GetScrollOffset() - static_cast<float>(direction) * SCROLL_STEP;
    box->SetScrollOffset(std::clamp(offset, 0.f, box->GetScrollOffsetOfEnd()));
}
