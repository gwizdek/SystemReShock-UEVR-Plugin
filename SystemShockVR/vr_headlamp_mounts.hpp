#pragma once

#include "vr_game_context.hpp"

namespace SDK {
class USpotLightComponent;
struct FRotator;
}
struct HeadlampTuning;

// The places where the headlamp's light can hang (VRHeadlamp). Each attaches the game's
// HeadlampLight and gives it its place. The light keeps the game's own roll of 90 degrees, which
// turns its light function (the cookie), not the beam.
class HeadlampMounts final
{
public:
    // The VR body's bone the lamp sits on. Its axes are the left controller's.
    static constexpr const wchar_t* kHandBone = L"LeftHand";

    // On the LeftHand bone, light_forward cm in front of the lamp, along the left controller.
    static bool on_hand(const GameContext& context, SDK::USpotLightComponent* light, const HeadlampTuning& tuning);
    // On PlayerCamera, which sits on the weapon's laser or barrel socket (or on the right
    // controller for the pipe), weapon_forward cm in front of it, so the weapon's shadow does not
    // cover it. The light points along the barrel with the weapon's own pitch.
    static bool on_weapon(const GameContext& context, SDK::USpotLightComponent* light, const HeadlampTuning& tuning);
    // On the VR body's HMDComponent, which UEVR moves with the headset, head_forward cm in front
    // of it. The light points where the player looks.
    static bool on_head(const GameContext& context, SDK::USpotLightComponent* light, const HeadlampTuning& tuning);

    // The place on PlayerCamera or HMDComponent again, after a tuning change.
    static void place_on_weapon(SDK::USpotLightComponent* light, const HeadlampTuning& tuning);
    static void place_on_head(SDK::USpotLightComponent* light, const HeadlampTuning& tuning);

    // Points the light along a world rotation, keeping its roll; reset_direction points it along
    // its parent again.
    static void set_world_direction(SDK::USpotLightComponent* light, const SDK::FRotator& rotation);
    static void reset_direction(SDK::USpotLightComponent* light);
};
