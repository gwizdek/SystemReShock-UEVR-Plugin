#pragma once

// The headlamp's tuning in the plugin window: the lamp's place, rotation and size on the left
// hand, where the light starts on the hand, the weapon and the head, how much the lamp glows while
// the light is on, and the blend curve (HeadlampTuning in vr_headlamp.hpp). A change moves the
// lamp at once. A button switches between hand and head mode. Nothing is saved; the next start
// uses the code's defaults.
class VRHeadlampTuning final
{
public:
    // Draws the section. Called from the plugin window while ImGui draws it.
    static void draw();
};
