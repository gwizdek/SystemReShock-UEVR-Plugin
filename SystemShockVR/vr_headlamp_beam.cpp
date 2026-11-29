#include "vr_headlamp_beam.hpp"

#include <algorithm>

#include "SDK/Engine_classes.hpp"

using namespace SDK;

namespace {

// The light function's fade distance with the cookie on: the game's own value. The fade only
// hides aliasing far away; at 0 it hides the cookie everywhere.
constexpr float kCookieFadeDistance = 100000.f;
constexpr float kDimmedAttenuationRadius = 1.f;

float attenuation_radius(const HeadlampBeam& beam, bool dimmed) {
    return dimmed ? kDimmedAttenuationRadius : beam.attenuation_radius;
}

// bUseInverseSquaredFalloff has no setter. Changing the intensity units recreates the light's
// render state, which picks up the new falloff, so the units go through the other value first.
void set_falloff(USpotLightComponent* light, bool inverse_squared) {
    const ELightUnits units = inverse_squared ? ELightUnits::Candelas : ELightUnits::Unitless;
    if (light->bUseInverseSquaredFalloff == inverse_squared && light->IntensityUnits == units) {
        return;
    }
    light->bUseInverseSquaredFalloff = inverse_squared;
    light->SetIntensityUnits(inverse_squared ? ELightUnits::Unitless : ELightUnits::Candelas);
    light->SetIntensityUnits(units);
}

void set_cone(USpotLightComponent* light, const HeadlampBeam& beam) {
    const float outer = std::clamp(beam.outer_cone, 1.f, 80.f);
    light->SetOuterConeAngle(outer);
    light->SetInnerConeAngle(std::clamp(beam.inner_cone, 0.f, outer));
}

} // namespace

void HeadlampBeamLight::apply(USpotLightComponent* light, const HeadlampBeam& beam, bool dimmed) {
    set_falloff(light, beam.inverse_squared);
    set_cone(light, beam);
    light->SetIntensity(intensity(beam));
    light->SetAttenuationRadius(attenuation_radius(beam, dimmed));
    light->SetLightFalloffExponent(beam.falloff_exponent);
    light->SetLightFunctionFadeDistance(beam.cookie ? kCookieFadeDistance : 0.f);
    light->SetVolumetricScatteringIntensity(beam.volumetric_scattering);
    light->SetCastShadows(true);
}

void HeadlampBeamLight::set_dimmed(USpotLightComponent* light, const HeadlampBeam& beam, bool dimmed) {
    light->SetAttenuationRadius(attenuation_radius(beam, dimmed));
}

float HeadlampBeamLight::intensity(const HeadlampBeam& beam) {
    return beam.inverse_squared ? beam.intensity_candela : beam.intensity;
}
