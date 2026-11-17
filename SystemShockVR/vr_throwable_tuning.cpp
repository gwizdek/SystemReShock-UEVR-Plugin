#include "vr_throwable_tuning.hpp"

#include "imgui/imgui.h"

#include "vr_controllers.hpp"
#include "vr_projectile_trace.hpp"
#include "vr_throwable_profiles.hpp"

void VRThrowableTuning::draw() {
    if (!ImGui::CollapsingHeader("Throw tuning")) {
        return;
    }
    draw_physical_throw();
    draw_trace_style();
    draw_tracking();
    draw_velocity();
    draw_profiles();
}

// Off, grenades keep the vanilla throw, which shows the predicted path (vr_projectile_trace).
void VRThrowableTuning::draw_physical_throw() {
    bool grenades = ThrowableProfiles::physical_grenade_throw();
    if (ImGui::Checkbox("Physical grenade throw", &grenades)) {
        ThrowableProfiles::set_physical_grenade_throw(grenades);
    }
}

// The aimed throw's path. The colour is linear; brightness multiplies it.
void VRThrowableTuning::draw_trace_style() {
    ImGui::SeparatorText("Grenade path");
    if (!VRProjectileTrace::style_loaded()) {
        ImGui::TextUnformatted("Loads with the first tick in play.");
        return;
    }
    ProjectileTraceStyle& style = VRProjectileTrace::style();
    ImGui::ColorEdit3("Colour", style.color, ImGuiColorEditFlags_Float);
    bool edited = ImGui::IsItemDeactivatedAfterEdit();
    ImGui::SliderFloat("Brightness", &style.brightness, 0.f, 20.f, "%.1f");
    edited |= ImGui::IsItemDeactivatedAfterEdit();
    if (edited) {
        VRProjectileTrace::request_save();
    }
}

// The runtime's tracking state, so a test shows whether the runtime clears it on a lost controller.
void VRThrowableTuning::draw_tracking() {
    ImGui::SeparatorText("Controller tracking");
    ImGui::TextWrapped("Runtime state: %s", VRControllers::tracking_status().c_str());
    ImGui::Text("Left: %s   Right: %s",
        VRControllers::tracking_name(VRControllers::get(VRHand::Left).tracking),
        VRControllers::tracking_name(VRControllers::get(VRHand::Right).tracking));
}

// Tracked samples only; see VRControllers::smoothed_velocity.
void VRThrowableTuning::draw_velocity() {
    VelocitySmoothing& smoothing = VRControllers::smoothing();
    ImGui::SeparatorText("Controller velocity");
    ImGui::Checkbox("Smooth velocity", &smoothing.enabled);
    ImGui::SliderInt("Smoothing ticks", &smoothing.ticks,
        VRControllers::kMinSmoothingTicks, VRControllers::kMaxSmoothingTicks);
    ImGui::Checkbox("Speed from last tick", &smoothing.speed_from_last_tick);
    SpeedHold& hold = VRControllers::speed_hold();
    ImGui::Checkbox("Speed hold", &hold.enabled);
    ImGui::SliderFloat("Hold [s]", &hold.hold_seconds, 0.05f, 0.5f, "%.2f");
    ImGui::SliderFloat("Hold steepness", &hold.steepness, 2.f, 16.f, "%.1f");
}

void VRThrowableTuning::draw_speed_mode(ThrowableProfile& profile) {
    int mode = static_cast<int>(profile.speed_mode);
    ImGui::RadioButton("Linear", &mode, static_cast<int>(ThrowSpeedMode::Linear));
    ImGui::SameLine();
    ImGui::RadioButton("Quadratic", &mode, static_cast<int>(ThrowSpeedMode::Quadratic));
    profile.speed_mode = static_cast<ThrowSpeedMode>(mode);
}

void VRThrowableTuning::draw_profiles() {
    ImGui::SeparatorText("Launch speed");
    for (ThrowableProfile* profile : ThrowableProfiles::all()) {
        ImGui::PushID(profile);
        ImGui::TextUnformatted(profile->name);
        draw_speed_mode(*profile);
        if (profile->speed_mode == ThrowSpeedMode::Quadratic) {
            ImGui::SliderFloat("a [s/u]", &profile->quadratic_a, 0.f, 0.05f, "%.4f");
            ImGui::SliderFloat("b", &profile->quadratic_b, 0.f, 6.f, "%.2f");
        }
        else {
            ImGui::SliderFloat("Speed scale", &profile->speed_scale, 0.5f, 6.f, "%.2f");
        }
        ImGui::SliderFloat("Pawn velocity share", &profile->pawn_velocity_share, 0.f, 1.f, "%.2f");
        ImGui::SliderFloat("Min speed [u/s]", &profile->min_speed, 0.f, 3000.f, "%.0f");
        ImGui::SliderFloat("Max speed [u/s]", &profile->max_speed, 100.f, 3000.f, "%.0f");
        ImGui::SliderFloat("Launch pitch offset [deg]", &profile->launch_pitch_offset, -45.f, 45.f, "%.1f");
        ImGui::PopID();
    }
}
