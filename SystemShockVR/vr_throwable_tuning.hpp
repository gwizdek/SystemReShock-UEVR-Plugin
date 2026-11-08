#pragma once

struct ThrowableProfile;

// The physical throw's tuning in the plugin window, for testing: the controller tracking state
// and velocity smoothing (vr_controllers.hpp) and each throwable's launch speed
// (vr_throwable_profiles.hpp).
// The values are not saved; the next start uses the defaults in the code.
class VRThrowableTuning final
{
public:
    // Draws the section. Called from the plugin window while ImGui draws it.
    static void draw();

private:
    static void draw_tracking();
    static void draw_velocity();
    static void draw_profiles();
    static void draw_speed_mode(ThrowableProfile& profile);
};
