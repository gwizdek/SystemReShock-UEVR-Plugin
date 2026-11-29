#include "vr_headlamp_tuning.hpp"

#include "imgui/imgui.h"

#include "vr_headlamp.hpp"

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
}
