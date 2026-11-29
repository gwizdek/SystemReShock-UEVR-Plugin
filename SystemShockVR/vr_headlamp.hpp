#pragma once

#include "vr_game_context.hpp"
#include "vr_headlamp_beam.hpp"

namespace SDK {
class UWIDGET_PlayerHUD_C;
}

// The lamp's place on the LeftHand bone, whose axes are the left controller's (X forward, Y right,
// Z up), and where the light starts. The plugin window changes these while testing
// (vr_headlamp_tuning); nothing is saved, the next start uses these defaults.
struct HeadlampTuning {
    // cm from the LeftHand bone.
    float location[3]{ 9.1f, -2.3f, -3.1f };
    // Pitch, yaw, roll in degrees.
    float rotation[3]{ -8.f, -84.f, 0.f };
    float scale{ 0.3f };
    // How far in front of the lamp the light starts, in cm along the hand's forward axis. The
    // plugin turns the light's shadows on, so a light inside the hand or the lamp would be
    // covered by their shadow.
    float light_forward{ 1.f };
    // The lamp's glow (its blue arrow and stripes) while the light is on; off it is 0. The
    // material reads it from custom primitive data 5, where game pickups put 1.
    float indicator_strength{ 1.f };
    // How far in front of PlayerCamera the light starts while the left hand reaches for a weapon's
    // grip, in cm.
    float weapon_forward{ 5.f };
    // How far in front of the head (HMDComponent) the light starts in head mode, in cm.
    float head_forward{ 10.f };
    // How fast the light turns toward the weapon as the left hand nears a grip: the hand's pose
    // weight w becomes (1 - e^(-k w)) / (1 - e^(-k)), steep at first and flat near the grip.
    // Near 0 it is linear.
    float blend_curve{ 10.f };
    // The light's beam: cone, cookie, falloff, brightness.
    HeadlampBeam beam{};
};

// Where the headlamp's light hangs. The lamp itself stays on the left hand in both modes.
enum class HeadlampMode { Hand, Head };

// The headlamp on the back of the left hand (documentation/pr/headlamp.md).
//
// The lamp is the VR body's HeadlampMesh, on the LeftHand bone. _BP_VRBody.UpdateHeadlamp shows
// it while a vision unit of either version is in the inventory. The plugin places it as
// HeadlampTuning says and moves the game's HeadlampLight (PAWN_Hacker_Implant) onto it.
//
// The light is on while the installed vision unit is switched on, with either version: the game
// lights it only for the headlamp, not for the infrared unit that replaces it. While on, it has
// the beam of HeadlampTuning::beam (the game's cone and cookie, a longer reach, shadows), a lower
// energy drain, and the lamp glows. The lamp's
// pickup glint is stopped (PickupGlint). The light points along the left
// controller. As soon as the left hand reaches for a weapon's offhand grip the light hangs on
// PlayerCamera, a little in front of it, and turns from the hand's forward to the barrel's (with
// the weapon's own pitch) by the hand's pose weight (VRHeadlampAim). In head mode the light hangs on the head instead and points where the player
// looks; the gesture in VRHeadlampModeGesture switches the mode.
class VRHeadlamp final
{
public:
    // After the VR body is made: places the lamp and puts the light on it. When the vision unit
    // is on, the next update applies the light's settings again.
    static void initialize(const GameContext& context);

    // Each tick: places the lamp again after the plugin window changed the tuning, switches the
    // light with the vision unit, keeps its settings while it is on, and in hand mode hangs it on
    // the weapon while the left hand reaches for the weapon's grip.
    static void update(const GameContext& context, SDK::UWIDGET_PlayerHUD_C* neural_hud);

    // Switches between hand and head mode at once. On the game thread (the gesture).
    static void toggle_mode(const GameContext& context);
    // The same from the plugin window; the next update switches.
    static void request_mode_toggle();
    static HeadlampMode mode();

    // The values the plugin window changes. After a change it calls request_lamp_update, and
    // the next update places the lamp on the game thread.
    static HeadlampTuning& tuning();
    static void request_lamp_update();
    // After a change of HeadlampTuning::beam; the next update applies it while the light is on.
    static void request_beam_update();

    // True while the light is on.
    static bool is_on();
    // How far the light turns toward the weapon, 0 to 1, or a negative value while the left hand
    // is not near a weapon grip. For the plugin window.
    static float weapon_blend();
    // True while the light hangs on PlayerCamera. For the plugin window.
    static bool is_on_weapon();

    // While the item selector is open the light reaches almost nowhere, so it does not light up
    // the selector in front of the player.
    static void set_dimmed(const GameContext& context, bool dimmed);
};
