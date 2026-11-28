#include "vr_headlamp_tuning.hpp"

#include "imgui/imgui.h"

#include "vr_headlamp.hpp"

void VRHeadlampTuning::draw() {
    if (!ImGui::CollapsingHeader("Headlamp tuning")) {
        return;
    }
    ImGui::Text("Light: %s, on the %s", VRHeadlamp::is_on() ? "on" : "off", VRHeadlamp::light_mount_name());
    HeadlampTuning& tuning = VRHeadlamp::tuning();
    bool changed = false;
    ImGui::TextWrapped("Lamp on the LeftHand bone: X forward, Y right, Z up.");
    changed |= ImGui::SliderFloat3("Location [cm]", tuning.location, -20.f, 20.f, "%.1f");
    changed |= ImGui::SliderFloat3("Pitch, yaw, roll [deg]", tuning.rotation, -180.f, 180.f, "%.0f");
    changed |= ImGui::SliderFloat("Scale", &tuning.scale, 0.05f, 1.5f, "%.2f");
    changed |= ImGui::SliderFloat("Light in front of the lamp [cm]", &tuning.light_forward, 0.f, 30.f, "%.1f");
    changed |= ImGui::SliderFloat("Indicator strength (light on)", &tuning.indicator_strength, 0.f, 20.f, "%.1f");
    if (ImGui::Button("Defaults")) {
        tuning = HeadlampTuning{};
        changed = true;
    }
    if (changed) {
        VRHeadlamp::request_lamp_update();
    }
}
