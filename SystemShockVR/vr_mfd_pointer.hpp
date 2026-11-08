#pragma once
#include <chrono>

#include "SDK/WIDGET_PlayerHUD_classes.hpp"

// Drives the MFD with the game's own virtual mouse. The MFD widgets are perspective mesh
// widgets under WIDGET_PlayerHUD.PANEL_Camera, a UCameraPanelWidget that does its own hit
// testing against a virtual mouse position. The game uses the same calls for gamepads
// (PAWN_Hacker_Simple::UpdateGamepadCursor and WIDGET_PlayerHUD::InvokeNavManager), so no
// Windows input is sent and the OS cursor does not move.
class VRMFDPointer final
{
public:
    enum class Button { Left, Right };

    // Moves the virtual mouse to where the right hand points at the MFD mask. Does nothing
    // while the hand points elsewhere.
    static void move_to_hand(SDK::UWIDGET_PlayerHUD_C* hud, SDK::APawn* pawn);
    // Presses or releases a virtual mouse button. A release is only sent for a button this
    // class pressed.
    static void set_button(SDK::UWIDGET_PlayerHUD_C* hud, Button button, bool down);
    // Releases every virtual mouse button, for example when the MFD closes.
    static void release_buttons(SDK::UWIDGET_PlayerHUD_C* hud);
    // Stands in for the mouse wheel: direction is +1 for up, -1 for down and 0 for none.
    // Steps repeat while the direction is held. The map tab zooms, the media tab scrolls
    // its list or the open log.
    static void scroll(SDK::UWIDGET_PlayerHUD_C* hud, SDK::APawn* pawn, int direction);

    VRMFDPointer() = delete;

private:
    // A Slate wheel step scrolls a scroll box by about 32 units.
    static inline constexpr float SCROLL_STEP{ 32.f };
    static inline constexpr float SCROLL_REPEAT_S{ 0.05f };
    // One map zoom step changes the zoom by a tenth of its range.
    static inline constexpr float ZOOM_REPEAT_S{ 0.2f };
    // ENUM_MFDTabCategory values; the generated enumerator names do not match the tabs.
    static inline constexpr SDK::ENUM_MFDTabCategory MAP_TAB{ 1 };
    static inline constexpr SDK::ENUM_MFDTabCategory MEDIA_TAB{ 3 };

    // A pointer movement smaller than this does not count as a gamepad cursor movement.
    static inline constexpr float MOVED_PX{ 1.f };

    static inline SDK::FVector2D m_last_pointer{};
    static inline bool m_left_down{ false };
    static inline bool m_right_down{ false };
    static inline int m_scroll_direction{ 0 };
    static inline std::chrono::steady_clock::time_point m_next_scroll_step{};

    static void mark_cursor_moved(SDK::APawn* pawn, const SDK::FVector2D& desktop);
    static SDK::FKey mouse_key(Button button);
    static bool& button_state(Button button);
    static bool is_scroll_step_due(int direction);
    // Returns the seconds until the next step, or 0 when nothing could scroll.
    static float scroll_step(SDK::UWIDGET_PlayerHUD_C* hud, SDK::APawn* pawn, int direction);
    static void scroll_box(SDK::UScrollBox* box, int direction);
};
