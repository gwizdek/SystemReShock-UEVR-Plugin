#pragma once

struct ThrowableProfile;

// The throw's tuning in the plugin window: the physical grenade throw switch, the grenade
// path's colour and brightness (vr_projectile_trace.hpp), the controller tracking state and
// velocity smoothing (vr_controllers.hpp) and each throwable's launch speed
// (vr_throwable_profiles.hpp).
// Only the path's colour and brightness are saved, to the mod's ini when an edit ends; the
// next start uses the code's defaults for the rest.
class VRThrowableTuning final
{
public:
    // Draws the section. Called from the plugin window while ImGui draws it.
    static void draw();

private:
    static void draw_physical_throw();
    static void draw_trace_style();
    static void draw_tracking();
    static void draw_velocity();
    static void draw_profiles();
    static void draw_speed_mode(ThrowableProfile& profile);
};
