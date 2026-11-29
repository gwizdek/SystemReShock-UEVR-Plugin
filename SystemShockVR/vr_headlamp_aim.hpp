#pragma once

#include "vr_game_context.hpp"

namespace SDK {
class USpotLightComponent;
}
struct HeadlampTuning;

// Where the light points in the headlamp's hand mode (VRHeadlamp): along the left controller.
// As soon as the left hand reaches for a weapon's offhand grip (it channels the grip and its pose
// weight is above 0) the light hangs on PlayerCamera (HeadlampMounts::on_weapon) and turns from
// the hand's forward to the barrel's by the pose weight eased out.
class VRHeadlampAim final
{
public:
    // Each tick while the light is on in hand mode.
    static void update(const GameContext& context, SDK::USpotLightComponent* light, const HeadlampTuning& tuning);
    // Ends the weapon mount and the blend, so the light is on the hand along the left controller.
    // When the light turns off and when the mode changes.
    static void leave(const GameContext& context, SDK::USpotLightComponent* light, const HeadlampTuning& tuning);
    // Forgets the state without touching the light. After the VR body is made.
    static void reset();

    // How far the light turns toward the weapon, 0 to 1, or a negative value while the left hand
    // is not near a weapon grip.
    static float weapon_blend();
    // True while the light hangs on PlayerCamera.
    static bool is_on_weapon();
};
