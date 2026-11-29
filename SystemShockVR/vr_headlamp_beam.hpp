#pragma once

namespace SDK {
class USpotLightComponent;
}

// The headlamp light's beam (documentation/pr/headlamp.md). The plugin window changes these
// while testing (vr_headlamp_tuning); nothing is saved, the next start uses these defaults.
//
// The game's M_Headlamp_LightFunction projects the cookie T_HeadlampCookie (a bright centre,
// rings and a soft spill) over the whole cone, so the cone sets the beam's size and the cookie
// its shape. The cone angles are half-angles from the light's axis, as in Unreal.
struct HeadlampBeam {
    // The game's cone. Inside the inner angle the cone does not dim the light; the cookie does.
    float inner_cone{ 30.f };
    float outer_cone{ 35.f };
    // Shows the cookie. Off, the light function fades to the light's DisabledBrightness (0.5)
    // everywhere, a flat disc at half brightness.
    bool cookie{ true };
    // Off: the range falloff (1 - (d / radius)^2)^exponent, nearly even brightness up to a few
    // metres and dark at the attenuation radius. On: physical inverse square falloff in
    // candela, very bright close by and dim a few metres away.
    bool inverse_squared{ false };
    // Brightness with the range falloff, unitless.
    float intensity{ 2.f };
    // Brightness with the inverse square falloff, in candela.
    float intensity_candela{ 0.5f };
    float falloff_exponent{ 10.f };
    // cm. Nothing is lit beyond it.
    float attenuation_radius{ 5000.f };
    // How strongly the beam lights volumetric fog.
    float volumetric_scattering{ 0.1f };
};

// Applies a HeadlampBeam to the game's HeadlampLight.
class HeadlampBeamLight final
{
public:
    // Applies the whole beam, with shadows on. While dimmed (item selector open) the light
    // reaches almost nowhere.
    static void apply(SDK::USpotLightComponent* light, const HeadlampBeam& beam, bool dimmed);
    // Sets only the attenuation radius for the dimmed state.
    static void set_dimmed(SDK::USpotLightComponent* light, const HeadlampBeam& beam, bool dimmed);
    // The intensity apply sets, for the falloff the beam uses.
    static float intensity(const HeadlampBeam& beam);
};
