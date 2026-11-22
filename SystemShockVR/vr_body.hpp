#pragma once

#include "SDK/Engine_structs.hpp"
#include "SDK/COMP_HackerInventory_classes.hpp"
#include "SDK/WIDGET_PlayerHUD_classes.hpp"

#include "BridgeSDK/_BP_VRBody_classes.hpp"

class VRBody final
{
private:
    static inline float m_mfd_depth{ 150.f };

public:
    static SDK::A_BP_VRBody_C* initialize_vr_body(SDK::APAWN_Hacker_Simple_C* pawn);
    // Applies the VR options from the mod's ini to the body: after a spawn, and again when
    // the player presses Apply on the VR options page. For now that is the player height.
    static void apply_custom_vr_game_options(SDK::A_BP_VRBody_C* vr_body);
    // Tells the VR body which throwables the plugin throws physically. The hand interaction
    // turns the laser pointer on for a held grenade or mine only while its flag is false.
    static void apply_physical_throw_flags(SDK::A_BP_VRBody_C* vr_body);
    //static SDK::A_BP_VRBody_C* initialize_vr_body(SDK::APAWN_Hacker_Implant_C* pawn);
    // Removes the physics bodies of the pawn mesh's forearms, hands and fingers, so they no
    // longer cut the laser beam. Called from initialize_vr_body.
    static void remove_pawn_forearm_bodies(SDK::APAWN_Hacker_Simple_C* pawn);
    static void initialize_laser_dot();
    static void overwrite_hacker_crouch_animations();
    static void set_weapon_mesh_visibility(bool visible);
    static void set_player_response_to_collision_channel(SDK::ECollisionChannel channel, SDK::ECollisionResponse response);
    static void reset_player_camera();
    static void align_control_yaw_to_look_pivot(SDK::APAWN_Hacker_Simple_C* pawn);
    // Show and hide the whole VR body as an actor (SetActorHiddenInGame), together with the
    // actors attached to it and the pawn's weapon mesh. The Visible flag of each component
    // stays as the Blueprints and the plugin set it, so a mesh a Blueprint has hidden stays hidden.
    static void show_vr_body();
    static void hide_vr_body();
    // Opens each hand whose grip is not held, as a grip release does in Citadel Station (the
    // right hand only while it holds no weapon). The plugin sets the poses on grip press and
    // release only in Citadel Station, so a grip let go in the MFD, the pause menu or an
    // interaction would leave the hand pointing.
    static void open_released_hands(bool left_grip_held, bool right_grip_held);
    static void hide_neural_hud_widgets(SDK::A_BP_VRBody_C* vr_body);
    static bool is_valid_hacker_implant();
    static void initialize_ads();

    // Minimap / Media Display
    static void initialize_minimap(SDK::UWIDGET_PlayerHUD_C* neural_hud);
    static void set_media_display_visibility(bool visible);

    // Hacker Hardware
    static void initialize_hacker_hardware(SDK::UWIDGET_PlayerHUD_C* neural_hud);

    // Active Hazard (poison / radiation) indicator reparented into a 3D widget component
    static void initialize_active_hazard(SDK::UWIDGET_PlayerHUD_C* neural_hud);

    // Unread media (email) icon: moved from the left screen edge to the top centre, under the
    // compass, where the headset shows it. Its material is replaced by the Core pak.
    static void initialize_unread_media_icon(SDK::UWIDGET_PlayerHUD_C* neural_hud);

    // Subtitles: moved from 300px to 400px below the HUD centre, in the slot and in TransitionMFD.
    static void initialize_subtitles(SDK::UWIDGET_PlayerHUD_C* neural_hud);

    static void initialize_hand_item_collisions();
    static void set_debug_widget_visibility(bool visible);


    //void set_player_response_to_all_collision_channels(SDK::ECollisionResponse response);
};