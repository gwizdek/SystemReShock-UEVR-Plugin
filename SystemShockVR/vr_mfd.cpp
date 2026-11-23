#include <windows.h>

#include "uevr/API.hpp"

#include "SDK/SystemReShock_classes.hpp"
#include "SDK/PAWN_Hacker_Implant_classes.hpp"
#include "SDK/PAWN_Hacker_Simple_classes.hpp"
#include "SDK/CON_Hacker_classes.hpp"

#include "SDK/WIDGET_SimpleHUD_classes.hpp"
#include "SDK/WIDGET_CrosshairCursor_classes.hpp"
#include "SDK/WIDGET_Minimap_classes.hpp"
#include "SDK/WIDGET_MultiFunctionDisplayTabs_classes.hpp"
#include "SDK/WIDGET_MFDControllerBumpers_classes.hpp"

#include "BridgeSDK/_BP_DebugWidgetComponent_classes.hpp"
#include "BridgeSDK/_BP_MFDMaskComponent_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"
#include "BridgeSDK/_BP_HandInteractionComponent_classes.hpp"
#include "BridgeSDK/_BP_InteractablesHighlighter_classes.hpp"
#include "BridgeSDK/_BP_LaserDot_classes.hpp"
#include "BridgeSDK/_BP_HackerHardware_classes.hpp"

#include "vr_mfd.hpp"
#include "vr_mfd_pointer.hpp"
#include "vr_mfd_inventory.hpp"
#include "vr_plugin_shared.hpp"
#include "vr_weapon_draw.hpp"
#include "plugin_utils.hpp"

extern SDK::A_BP_VRBody_C* g_vr_body;

using namespace uevr;
using namespace SDK;

// -------------------------------------------------------------------------------------
// MFD
// -------------------------------------------------------------------------------------

// Called from on_post_calculate_stereo_view_offset, where UEVR has already added the HMD to
// the view rotation.
void VRMFD::save_view_rotation(const UEVR_Rotatorf* rotation) {
    if (rotation == nullptr) return;
    m_view_rotation = SDK::FRotator{ rotation->pitch, rotation->yaw, rotation->roll };
    m_has_view_rotation = true;
}

// Turns the MFD and the UEVR UI layer to where the player looks, without moving the view.
// UEVR draws the UI layer in front of the control rotation: yaw from the control rotation,
// pitch from it too while VR_DecoupledPitchUIAdjust is on. MFDMaskComponent::Show takes the
// yaw from the pawn, which follows the control rotation, and the pitch from HMDComponent.
// So the control rotation is set to the head, and recenter_view() moves UEVR's rotation
// offset by the same yaw, which keeps the view where it is. With decoupled pitch the control
// pitch does not reach the view. This is what UEVR's head aim (aim method 1) does each tick.
void VRMFD::face_head(SDK::APawn* pawn, const UEVR_VRData* vr) {
    try {
        if (!m_has_view_rotation || pawn == nullptr || pawn->Controller == nullptr) {
            API::get()->log_warn("[vr_mfd][face_head] No view rotation or controller yet, MFD keeps the control rotation");
            return;
        }
        pawn->Controller->SetControlRotation(SDK::FRotator{ m_view_rotation.Pitch, m_view_rotation.Yaw, 0.f });
        vr->recenter_view();
        API::get()->log_warn("[vr_mfd][face_head] Control rotation set to the head: pitch=%.1f yaw=%.1f",
            m_view_rotation.Pitch, m_view_rotation.Yaw);
    }
    catch (...) {
        API::get()->log_error("[vr_mfd][face_head] Exception");
    }
}

// moves MFD panel 10% up
void VRMFD::align_mfd_panel(UWIDGET_PlayerHUD_C* neural_hud) {
    if (!SDK::UKismetSystemLibrary::IsValid(neural_hud->Panel_MultiFunctionDisplay)) {
        API::get()->log_error("[vr_mfd][align_mfd_panel] Invalid Panel_MultiFunctionDisplay");
        return;
    }
    auto slot = (SDK::UCanvasPanelSlot*)neural_hud->Panel_MultiFunctionDisplay->Slot;
    slot->SetAlignment({ 0.5f, 1.0f });
    slot->SetAnchors(SDK::FAnchors{ {0.5f, 0.9f}, {0.5f, 0.9f} });
}

// The title screen (WIDGET_SplashScreen_Title.ToggleCursor, WIDGET_PreGameScreen) registers its
// crosshair as the software mouse cursor for EMouseCursor None and Default, and the game does not
// set it back. In the MFD the game shows the mouse cursor, so Slate draws that crosshair at the
// Windows cursor, which the game centres when the MFD opens and the plugin does not move: a
// second cursor that never moves. WIDGET_EmptyCursor, the game's configured default software
// cursor, replaces it. The title screen registers its crosshair again when it opens.
void VRMFD::hide_software_cursor() {
    static const wchar_t* kEmptyCursorClass = L"/Game/Blueprints/UI/HUD/Widgets/WIDGET_EmptyCursor.WIDGET_EmptyCursor_C";
    auto* ctrl = static_cast<SDK::APlayerController*>(g_vr_body->HackerPawn()->Controller);
    SDK::UClass* empty_class = PluginUtils::load_class(kEmptyCursorClass);
    if (ctrl == nullptr || empty_class == nullptr) {
        API::get()->log_error("[vr_mfd][hide_software_cursor] No controller or no WIDGET_EmptyCursor class");
        return;
    }
    SDK::UUserWidget* empty = SDK::UWidgetBlueprintLibrary::Create(ctrl, empty_class, ctrl);
    if (empty == nullptr) {
        API::get()->log_error("[vr_mfd][hide_software_cursor] Could not create WIDGET_EmptyCursor");
        return;
    }
    ctrl->SetMouseCursorWidget(SDK::EMouseCursor::None, empty);
    ctrl->SetMouseCursorWidget(SDK::EMouseCursor::Default, empty);
}

// The tab bar shows the gamepad's LB and RB as "previous tab" and "next tab" in gamepad mode.
// In VR the plugin does not switch tabs with them, and RB (the grip) is the right click, so the
// legends are hidden. Hidden, not collapsed, so the tabs keep their places. The game does not
// change this widget's visibility, but a new HUD comes with every level, so it runs on every
// MFD opening.
void VRMFD::hide_tab_bumper_legends() {
    SDK::UWIDGET_PlayerHUD_C* hud{ nullptr };
    // show_mfd runs only for the station pawn (PAWN_Hacker_Implant).
    static_cast<SDK::APAWN_Hacker_Implant_C*>(g_vr_body->HackerPawn())->GetNeuralHUD(&hud);
    if (!SDK::UKismetSystemLibrary::IsValid(hud) || hud->WIDGET_MultiFunctionDisplayTabs == nullptr) {
        API::get()->log_error("[vr_mfd][hide_tab_bumper_legends] No HUD or tab bar");
        return;
    }
    auto* bumpers = hud->WIDGET_MultiFunctionDisplayTabs->WIDGET_MFDControllerBumpers;
    if (bumpers != nullptr) {
        bumpers->SetVisibility(SDK::ESlateVisibility::Hidden);
    }
}

void VRMFD::show_mfd() {
    try {
        if (g_vr_body == nullptr) {
            API::get()->log_error("[plugin][show_mfd] Invalid vr_body");
            return;
        }

        // The mask is a component of the VR body actor. When the MFD opens straight from a state
        // that hid the whole body (VRBody::hide_vr_body), the actor must be shown for the mask.
        g_vr_body->SetActorHiddenInGame(false);
        g_vr_body->MFDMaskComponent()->SetCollisionResponseToChannel(
            WIDGET_INTERACTION_TRACE_CHANNEL, SDK::ECollisionResponse::ECR_Block
        );
        g_vr_body->MFDMaskComponent()->Show(1.0f, VRMFD::m_mfd_depth);
        
        if (!g_vr_body->IsWeaponHolstered()) {
            // use holster weapon button: holster weapon
            SDK::FKey h_key_name{
                .KeyName = SDK::UKismetStringLibrary::Conv_StringToName(L"H")
            };
            g_vr_body->HackerPawn()->InpActEvt_Real_ToggleEquip_K2Node_InputActionEvent_64(h_key_name);
            VRMFD::m_had_equipped_weapon = true;
        }
        else {
            VRMFD::m_had_equipped_weapon = false;
        }
        
        g_vr_body->LaserDot()->SetLaserVisibility(false, true, 0.f);
        g_vr_body->EnableRangedInteractions(false);
        g_vr_body->InteractablesHighlighterRight()->Disable();
        g_vr_body->InteractablesHighlighterLeft()->Disable();

        hide_software_cursor();
        hide_tab_bumper_legends();
    }
    catch (...) {
        API::get()->log_error("[plugin][show_mfd] Exception");
    }
}

// Undoes show_mfd. Called only when the state goes from MFD to Citadel Station. Other entries
// into Citadel Station must not run it: after a loaded save or the pause menu it would turn off
// the laser of the weapon in the hand. The pause menu does not close the MFD (the menu button
// closes the MFD first, and the pause on a gamepad disconnect leaves it open), so closing the
// MFD always comes through here.
void VRMFD::close_mfd(UWIDGET_PlayerHUD_C* neural_hud) {
    try {
        if (g_vr_body == nullptr) {
            API::get()->log_error("[vr_mfd][close_mfd] Invalid vr_body");
            return;
        }

        g_vr_body->InteractablesHighlighterRight()->Enable();
        g_vr_body->InteractablesHighlighterLeft()->Enable();
        // A weapon drawn again below turns its own laser back on (_BP_VRBody ChangeEquippedWeapon).
        g_vr_body->LaserDot()->SetLaserVisibility(false, false, 0.f);
        g_vr_body->EnableRangedInteractions(false);

        g_vr_body->MFDMaskComponent()->SetCollisionResponseToChannel(
            WIDGET_INTERACTION_TRACE_CHANNEL, SDK::ECollisionResponse::ECR_Ignore
        );
        g_vr_body->MFDMaskComponent()->Hide();

        if (g_vr_body->IsWeaponHolstered() && VRMFD::m_had_equipped_weapon &&
            VRWeaponDraw::can_draw(g_vr_body->HackerPawn()->COMP_HackerInventory)) {
            // use holster weapon button: show weapon
            SDK::FKey h_key_name{
                .KeyName = SDK::UKismetStringLibrary::Conv_StringToName(L"H")
            };
            g_vr_body->HackerPawn()->InpActEvt_Real_ToggleEquip_K2Node_InputActionEvent_64(h_key_name);
        }

        // The MFD handler presses virtual mouse buttons for the trigger and the grip. When the
        // MFD closes while one is held, the handler no longer runs to release it.
        if (SDK::UKismetSystemLibrary::IsValid(neural_hud)) {
            VRMFDPointer::release_buttons(neural_hud);
        }
        VRMFDInventory::restore();
    }
    catch (...) {
        API::get()->log_error("[vr_mfd][close_mfd] Exception");
    }
}

// Sets up the play UI on every entry into Citadel Station: after the MFD, the pause menu, an
// interactable, a cinematic and a loaded save.
void VRMFD::restore_play_ui(SDK::ACON_Hacker_C* ctrl) {
    try {
        if (g_vr_body == nullptr) {
            API::get()->log_error("[vr_mfd][restore_play_ui] Invalid vr_body");
            return;
        }

        // The wrist shows the hardware buttons all the time. The HUD starts with the Energy
        // Shield, Sensaround and EnviroPak buttons collapsed, and the game collapses them again
        // when the MFD closes (WIDGET_PlayerHUD.UpdateHardwareIcons).
        g_vr_body->HackerHardware()->SetWidgetVisibility(true);

        // A keyboard key or mouse button switches the game to keyboard and mouse mode
        // (CON_Hacker's any-key handler), for example Escape closing the pause menu. The
        // per-tick SetIsUsingGamepad(true) runs only in the XInput callback, so without VR input
        // the legends would show keyboard keys until the next controller input.
        if (ctrl != nullptr) {
            ctrl->SetIsUsingGamepad(true);
        }
    }
    catch (...) {
        API::get()->log_error("[vr_mfd][restore_play_ui] Exception");
    }
}

void VRMFD::set_crosshair_cursor_scale(UWIDGET_PlayerHUD_C* neural_hud, float* scale) {
    if (neural_hud != nullptr && neural_hud->WIDGET_CrosshairCursor != nullptr) {
        neural_hud->WIDGET_CrosshairCursor->MESH_CrosshairCursor->SetRenderScale({ *scale, *scale });
    }
}


bool VRMFD::calculate_uevr_ui_params(const UEVR_VRData* vr, SDK::UWorld* world, char* ui_distance, char* ui_size) {
    try {
        float world_scale = PluginUtils::uevr_param_to_float(vr, "VR_WorldScale");

        int32 m_viewport_size_x{ 1920 }, m_viewport_size_y{ 1080 };
        // prepare correct ui distance and size
        SDK::APlayerController* ctrl = SDK::UGameplayStatics::GetPlayerController(world, 0);
        ctrl->GetViewportSize(&m_viewport_size_x, &m_viewport_size_y);

        int ret_ui_distance = snprintf(ui_distance, sizeof ui_distance, "%f", (1.f / world_scale) * ((VRMFD::m_mfd_depth / 100.f)));
        int ret_ui_size = snprintf(ui_size, sizeof ui_size, "%f", (float)((1.f / world_scale) * (m_viewport_size_y / 1000.f)));
        if (ret_ui_distance < 0 || ret_ui_size < 0) {
            API::get()->log_error("[plugin][calculate_corrected_ui_distance_size] Error calculating distance / size");
            return false;
        }
        return true;
    }
    catch (...) {
        API::get()->log_error("[plugin][show_mfd] Exception");
    }
    return false;
}