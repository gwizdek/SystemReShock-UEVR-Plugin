#include "vr_throwable_tuning.hpp"

#include "imgui/imgui.h"

#include "controller_tracking.hpp"
#include "vr_hand_motion.hpp"
#include "vr_throwable_profiles.hpp"

void VRThrowableTuning::draw() {
    if (!ImGui::CollapsingHeader("Throw tuning")) {
        return;
    }
    draw_tracking();
    draw_hand_motion();
    draw_validation();
    draw_profiles();
    if (ImGui::Button("Reset hand motion")) {
        VRHandMotion::settings() = {};
    }
}

// The runtime's tracking state, so a test shows whether the runtime clears it on a lost controller.
void VRThrowableTuning::draw_tracking() {
    static const char* const kStateNames[]{ "unknown", "tracked", "NOT TRACKED" };
    ImGui::SeparatorText("Controller tracking");
    ImGui::TextWrapped("Runtime state: %s", ControllerTracking::status().c_str());
    ImGui::Text("Left: %s   Right: %s",
        kStateNames[static_cast<int>(ControllerTracking::state(VRHand::Left))],
        kStateNames[static_cast<int>(ControllerTracking::state(VRHand::Right))]);
    ImGui::Checkbox("Use runtime tracking state", &VRHandMotion::settings().use_runtime_tracking);
}

void VRThrowableTuning::draw_hand_motion() {
    HandMotionSettings& settings = VRHandMotion::settings();
    ImGui::SeparatorText("Throw vector");
    ImGui::SliderFloat("Interp speed", &settings.interp_speed, 1.f, 60.f, "%.1f");
    ImGui::SliderFloat("Spin lead", &settings.spin_lead, 0.f, 2.f, "%.2f");
    ImGui::SliderFloat("Max spin lead [deg]", &settings.max_lead_degrees, 0.f, 45.f, "%.0f");
    ImGui::SliderInt("Min valid samples", &settings.min_samples, 2, 12);
    ImGui::SliderInt("Lost after invalid", &settings.lost_after, 1, 10);
    ImGui::SliderInt("Min samples before loss", &settings.min_samples_before_loss, 2, 12);
    ImGui::SliderFloat("Still speed [u/s]", &settings.still_speed, 0.f, 100.f, "%.0f");
    ImGui::TextDisabled("Only without the runtime tracking state:");
    ImGui::SliderFloat("Min travel [u]", &settings.min_travel, 0.f, 300.f, "%.0f");
    ImGui::SliderFloat("Min throw speed [u/s]", &settings.min_throw_speed, 0.f, 600.f, "%.0f");
}

void VRThrowableTuning::draw_validation() {
    HandMotionSettings& settings = VRHandMotion::settings();
    ImGui::SeparatorText("Sample checks");
    ImGui::SliderFloat("Max jump [u]", &settings.max_jump, 1.f, 100.f, "%.1f");
    ImGui::SliderFloat("Max slowdown [u/s2]", &settings.max_slowdown, 1000.f, 100000.f, "%.0f");
    ImGui::SliderFloat("Turn check speed [u/s]", &settings.turn_check_speed, 0.f, 500.f, "%.0f");
    ImGui::SliderFloat("Max turn [deg]", &settings.max_turn_degrees, 5.f, 180.f, "%.0f");
}

void VRThrowableTuning::draw_profiles() {
    ImGui::SeparatorText("Launch speed");
    for (ThrowableProfile* profile : ThrowableProfiles::all()) {
        ImGui::PushID(profile);
        ImGui::TextUnformatted(profile->name);
        ImGui::SliderFloat("Speed scale", &profile->speed_scale, 0.5f, 6.f, "%.2f");
        ImGui::SliderFloat("Gain", &profile->speed_gain, 0.f, 10.f, "%.2f");
        ImGui::SliderFloat("Gain start [u/s]", &profile->gain_start_speed, 10.f, 500.f, "%.0f");
        ImGui::PopID();
    }
}
