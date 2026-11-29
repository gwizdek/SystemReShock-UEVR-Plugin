#include "vr_headlamp_tuning.hpp"

#include "imgui/imgui.h"

#include "vr_headlamp.hpp"

namespace {

// The beam's values. Returns true when one changed.
bool draw_beam(HeadlampBeam& beam) {
    bool changed = false;
    ImGui::SeparatorText("Beam");
    changed |= ImGui::SliderFloat("Inner cone [deg]", &beam.inner_cone, 0.f, 80.f, "%.0f");
    changed |= ImGui::SliderFloat("Outer cone [deg]", &beam.outer_cone, 1.f, 80.f, "%.0f");
    changed |= ImGui::Checkbox("Cookie (beam pattern)", &beam.cookie);
    changed |= ImGui::Checkbox("Inverse square falloff", &beam.inverse_squared);
    if (beam.inverse_squared) {
        changed |= ImGui::SliderFloat("Intensity [cd]", &beam.intensity_candela, 0.01f, 20.f, "%.2f", ImGuiSliderFlags_Logarithmic);
    }
    else {
        changed |= ImGui::SliderFloat("Intensity", &beam.intensity, 0.1f, 50.f, "%.1f", ImGuiSliderFlags_Logarithmic);
        changed |= ImGui::SliderFloat("Falloff exponent", &beam.falloff_exponent, 0.5f, 16.f, "%.1f");
    }
    changed |= ImGui::SliderFloat("Attenuation radius [cm]", &beam.attenuation_radius, 500.f, 10000.f, "%.0f");
    changed |= ImGui::SliderFloat("Volumetric scattering", &beam.volumetric_scattering, 0.f, 1.f, "%.2f");
    return changed;
}

} // namespace

void VRHeadlampTuning::draw() {
    if (!ImGui::CollapsingHeader("Headlamp tuning")) {
        return;
    }
    const float blend = VRHeadlamp::weapon_blend();
    if (VRHeadlamp::mode() == HeadlampMode::Head) {
        ImGui::Text("Light: %s, on the head", VRHeadlamp::is_on() ? "on" : "off");
    }
    else if (VRHeadlamp::is_on_weapon()) {
        ImGui::Text("Light: %s, on the weapon", VRHeadlamp::is_on() ? "on" : "off");
    }
    else if (blend >= 0.f) {
        ImGui::Text("Light: %s, %.0f %% toward the weapon", VRHeadlamp::is_on() ? "on" : "off", blend * 100.f);
    }
    else {
        ImGui::Text("Light: %s, along the left hand", VRHeadlamp::is_on() ? "on" : "off");
    }
    HeadlampTuning& tuning = VRHeadlamp::tuning();
    bool changed = false;
    ImGui::TextWrapped("Lamp on the LeftHand bone: X forward, Y right, Z up.");
    changed |= ImGui::SliderFloat3("Location [cm]", tuning.location, -20.f, 20.f, "%.1f");
    changed |= ImGui::SliderFloat3("Pitch, yaw, roll [deg]", tuning.rotation, -180.f, 180.f, "%.0f");
    changed |= ImGui::SliderFloat("Scale", &tuning.scale, 0.05f, 1.5f, "%.2f");
    changed |= ImGui::SliderFloat("Light in front of the lamp [cm]", &tuning.light_forward, 0.f, 30.f, "%.1f");
    changed |= ImGui::SliderFloat("Light in front of the weapon [cm]", &tuning.weapon_forward, -20.f, 50.f, "%.1f");
    changed |= ImGui::SliderFloat("Light in front of the head [cm]", &tuning.head_forward, -20.f, 50.f, "%.1f");
    changed |= ImGui::SliderFloat("Indicator strength (light on)", &tuning.indicator_strength, 0.f, 20.f, "%.1f");
    // Read on the game thread every tick while the light blends; no lamp update needed.
    ImGui::SliderFloat("Blend curve (0 = linear)", &tuning.blend_curve, 0.f, 10.f, "%.1f");
    const bool beam_changed = draw_beam(tuning.beam);
    if (ImGui::Button("Switch hand / head")) {
        VRHeadlamp::request_mode_toggle();
    }
    ImGui::SameLine();
    if (ImGui::Button("Defaults")) {
        tuning = HeadlampTuning{};
        changed = true;
    }
    if (changed) {
        VRHeadlamp::request_lamp_update();
    }
    if (changed || beam_changed) {
        VRHeadlamp::request_beam_update();
    }
}
