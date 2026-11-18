#pragma once

struct ThrowableProfile;

// The throw's tuning in the plugin window: the physical grenade throw switch, the controller
// tracking state and velocity smoothing (vr_controllers.hpp) and each throwable's launch speed
// (vr_throwable_profiles.hpp). Nothing is saved; the next start uses the code's defaults.
class VRThrowableTuning final
{
public:
    // Draws the section. Called from the plugin window while ImGui draws it.
    static void draw();

private:
    static void draw_physical_throw();
    static void draw_tracking();
    static void draw_velocity();
    static void draw_profiles();
    static void draw_speed_mode(ThrowableProfile& profile);
};
