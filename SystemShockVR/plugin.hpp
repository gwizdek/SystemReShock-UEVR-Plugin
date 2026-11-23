#pragma once

#include <shared_mutex>
#include <string>

#include "imgui/imgui.h"
#include "imgui/imgui_impl_dx11.h"
#include "imgui/imgui_impl_dx12.h"
#include "imgui/imgui_impl_win32.h"

#include "rendering/d3d11.hpp"
#include "rendering/d3d12.hpp"
#include "reentrant_lock.hpp"

#include "uevr/Plugin.hpp"
#include "uevr/API.hpp"

#include "SDK/Engine_classes.hpp"
#include "SDK/UMG_classes.hpp"
#include "SDK/COMP_HackerInventory_classes.hpp"
#include "SDK/WIDGET_PlayerHUD_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"

#include "memo_structs.hpp"
#include "vr_plugin_shared.hpp"


#define PLUGIN_LOG_ONCE(...) { \
    static bool _logged_ = false; \
    if (!_logged_) { \
        _logged_ = true; \
        API::get()->log_info(__VA_ARGS__); \
    } }

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

using namespace uevr;
using namespace SDK;

SDK::A_BP_VRBody_C* g_vr_body{};

namespace SDK { class U_BP_DebugLog_C; }

class UEVRPlugin;
extern std::unique_ptr<UEVRPlugin> g_plugin;
struct ThrowContext;

class UEVRPlugin : public uevr::Plugin {

public:
    UEVRPlugin() = default;
    // The hot loader frees the DLL without a shutdown call, so the ImGui context and its
    // device objects are released here.
    virtual ~UEVRPlugin() { shutdown_imgui(); }

// -----------------------------------------------------------------------------
// Engine Tick measurements
// -----------------------------------------------------------------------------
private:
    const int CB_DURATION_SAMPLE_RATE = 100;
    bool m_xinput_cb_processed{ false };
    int m_cb_calls_count{ 0 };
    int m_ui_xinput_duration{ 0 };              // [microseconds]
    int m_ui_pre_engine_tick_duration{ 0 };     // [microseconds]

// -----------------------------------------------------------------------------
// ImGui. The ImGui section in plugin.cpp explains which thread runs what.
// -----------------------------------------------------------------------------
private:
    HWND m_wnd{};
    bool m_imgui_initialized{ false };
    int m_renderer_type{ -1 };
    // Taken by every ImGui entry point. Re-entrant because the window thread re-enters
    // on_message from inside ImGui's own SetCapture and ReleaseCapture calls; see
    // reentrant_lock.hpp for why it is not a std::mutex.
    ReentrantLock m_imgui_mutex;
    // Shown by the window. Written on the game thread by set_ui_level_name(), read on the
    // render thread.
    std::string m_ui_level_name;

public:
    void on_present() override;
    void on_device_reset() override;
    bool on_message(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) override;
    void on_post_render_vr_framework_dx11(ID3D11DeviceContext* context, ID3D11Texture2D* texture, ID3D11RenderTargetView* rtv) override;
    void on_post_render_vr_framework_dx12(ID3D12GraphicsCommandList* command_list, ID3D12Resource* rt, D3D12_CPU_DESCRIPTOR_HANDLE* rtv) override;

private:
    bool initialize_imgui();
    void create_imgui_context();
    void shutdown_renderer_backend();
    void shutdown_imgui();
    void begin_imgui_frame();
    void internal_frame();
    void draw_debug_section();
    void set_ui_level_name(const std::string& name);

// -----------------------------------------------------------------------------
// UEVR overrides
// -----------------------------------------------------------------------------
public:
    void on_initialize() override;
    void on_xinput_get_state(uint32_t* retval, uint32_t user_index, XINPUT_STATE* state) override;
    void on_pre_engine_tick(API::UGameEngine* engine, float delta) override;
    void on_post_engine_tick(API::UGameEngine* engine, float delta) override;
    void on_custom_event(const char* event_name, const char* event_data) override;
    void on_pre_calculate_stereo_view_offset(UEVR_StereoRenderingDeviceHandle, int view_index, float world_to_meters,
        UEVR_Vector3f* position, UEVR_Rotatorf* rotation, bool is_double) override;
    void on_post_calculate_stereo_view_offset(UEVR_StereoRenderingDeviceHandle, int view_index, float world_to_meters,
        UEVR_Vector3f* position, UEVR_Rotatorf* rotation, bool is_double) override;

// -----------------------------------------------------------------------------
// UEVR props
// -----------------------------------------------------------------------------
private:
    unsigned int m_default_aim_method{ 1 };

// -----------------------------------------------------------------------------
// Mod ImGui accessible props
// -----------------------------------------------------------------------------
private:
    bool m_ui_option_show_debug_view{ true };
    bool m_ui_option_auto_ads_enabled{ true };

// -----------------------------------------------------------------------------
// Pointers
// -----------------------------------------------------------------------------
private:
    UWorld* m_world{ nullptr };
    UCOMP_HackerInventory_C* m_inventory{ nullptr };
    UWIDGET_PlayerHUD_C* m_neural_hud{ nullptr };
    // The Blueprint debug log object, created once in on_initialize. Lives for the session.
    U_BP_DebugLog_C* m_bp_logger{ nullptr };
    //A_BP_VRBody_C* m_vr_body{ nullptr };
    AINTERACT_Laptop_C* m_intro_laptop{ nullptr };


    // motion controllers
    SDK::AActor* m_right_hand_actor{ nullptr };
    SDK::AActor* m_left_hand_actor{ nullptr };
    SDK::UMotionControllerComponent* m_rh_controller_component{ nullptr };
    SDK::UMotionControllerComponent* m_lh_controller_component{ nullptr };



// -----------------------------------------------------------------------------
// Watched props
// -----------------------------------------------------------------------------
private:
    MemoProperty<APawn*> m_pawn{ nullptr, nullptr };
    MemoProperty<EGameState> m_game_state{ GAME_STATE_UNDEFINED, GAME_STATE_UNDEFINED };
    MemoProperty<EPawnState> m_pawn_state{ PAWN_UNKNOWN, PAWN_UNKNOWN };
    MemoProperty<ULevel*> m_level{ nullptr, nullptr };
    MemoBoolean m_is_game_paused{ false };
    MemoBoolean m_is_crouching{ false };
    MemoProperty<bool> m_player_interacting{ false, false };
    MemoProperty<bool> m_mfd_visible{ false, false };
    MemoProperty<bool> m_is_media_display_visible{ false, false };
    MemoBoolean m_is_ads_active{ false };
    MemoBoolean m_UEVR_process_damage{ false };
    MemoBoolean m_is_using_laptop{ false };
    MemoBoolean m_is_head_lamp_active{ false };

    // pull gun mechanics
    MemoBoolean m_is_right_hand_reaching_backpack{ false };
    bool m_is_pulling_gun_out{ false };

    bool m_is_crouched{ false };
    //bool m_had_equipped_weapon{ false };

    // surgery machine / respawn chamber: seconds waited for the weapon holster to end before
    // PlayerCamera goes back to LookPivot; below 0 while no reset is pending
    float m_camera_reset_wait{ -1.f };

// -----------------------------------------------------------------------------
// Controller State
// -----------------------------------------------------------------------------
private:
    MemoTriggerInput m_gamepad_right_trigger{ true, 200, 100 };
    MemoTriggerInput m_gamepad_left_trigger{ false, 200, 100 };
    MemoInput m_gamepad_right_shoulder{ XINPUT_GAMEPAD_RIGHT_SHOULDER, "RIGHT_SHOULDER" };
    MemoInput m_gamepad_left_shoulder{ XINPUT_GAMEPAD_LEFT_SHOULDER, "LEFT_SHOULDER" };
    MemoInput m_gamepad_right_thumb{ XINPUT_GAMEPAD_RIGHT_THUMB, "RIGHT_THUMB" };
    MemoDualInput m_gamepad_left_thumb{ XINPUT_GAMEPAD_LEFT_THUMB, "LEFT_THUMB" };
    MemoInput m_gamepad_btn_a{ XINPUT_GAMEPAD_A, "BTN_A" };
    MemoDualInput m_gamepad_btn_b{ XINPUT_GAMEPAD_B, "BTN_B" };
    MemoInput m_gamepad_btn_x{ XINPUT_GAMEPAD_X, "BTN_X" };
    MemoDualInput m_gamepad_btn_y{ XINPUT_GAMEPAD_Y, "BTN_Y" };
    // customizable actions
    MemoInput m_hotbar_selector_button{ XINPUT_GAMEPAD_RIGHT_THUMB, "HOTBAR_SELECTOR_BUTTON" };
    MemoInput m_hardware_selector_button{ XINPUT_GAMEPAD_LEFT_THUMB, "HARDWARE_SELECTOR_BUTTON" };

    // utils
    int32 m_viewport_size_x{ 1920 }, m_viewport_size_y{ 1080 };
    FHitResult m_reusable_hit_result{};
    bool m_gui_visible{ true };
    bool m_trigger_test_1{ false };
    bool m_trigger_test_2{ false };
    //int32 m_native_fix_tick_counter{ -1 };

// -----------------------------------------------------------------------------
// Plugin
// -----------------------------------------------------------------------------
public:
    bool prepare_pointers();
    bool is_vr_xinput_slot(uint32_t user_index, const UEVR_VRData* vr);
    void update_game_state();
    void prepare_game_state();
    void flush_bp_log();
    void handle_smooth_turning(XINPUT_STATE* state);
    void handle_primary_item_selector(XINPUT_STATE* state, const UEVR_VRData* vr);
    void handle_game_state_change();
    void handle_deferred_camera_reset(float delta);
    void handle_level_change();
    void handle_media_display();
    void handle_mfd_interactions(XINPUT_STATE* state, bool closing_mfd);
    void handle_ads();
    void apply_vr_options_menu_settings();
    void handle_lean();
    void handle_cyberspace_look_pivot(const UEVR_VRData* vr);
    void apply_cyberspace_vr_settings(const UEVR_VRData* vr);
    void cleanup_pointers();
    bool is_valid_vr_body_hacker_implant_pawn();
    bool is_valid_vr_body_hacker_simple_pawn();
    void update_trailing_rotation(float delta);
    // Motion Controllers
    void initialize_mcs(SDK::APAWN_Hacker_Implant_C* pawn);
    static void cleanup_actors();
    void set_hacker_ui_visibility(bool visible);
    void try_melee();
    void try_set_intro_laptop_pointer();
    void handle_crouch();
    // What VRThrowable needs this call: the world, the Hacker pawn (nullptr for other pawns)
    // and the VR body.
    ThrowContext throw_context();
    void handle_head_lamp();
    void apply_head_lamp_settings();
    void set_head_lamp_brightness(float value);
 
    // Input handlers
    void handle_xinput(XINPUT_STATE* state, const UEVR_VRData* vr);
    void handle_citadel_station_xinput(XINPUT_STATE* state, const UEVR_VRData* vr);
    void handle_appartment_xinput(XINPUT_STATE* state, const UEVR_VRData* vr);
    void handle_vr_menu_xinput(XINPUT_STATE* state, const UEVR_VRData* vr);

    // Debug
    void open_debug_menu();

    SDK::AActor* Custom2DScreen{ nullptr };
};
