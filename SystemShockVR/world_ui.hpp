#pragma once

#include "SDK/CoreUObject_structs.hpp"

namespace SDK {
class AActor;
class UWidgetComponent;
}

// The shared world UI layer. Every widget component that should be drawn after DLSS is added
// here and drawn by one WorldUiLayer, so together they cost one post-process pass. The layer
// lives on the host given to add (the player pawn); an add with another host moves it there.
//
// WorldUi remembers every added component and its tint, so the debug checkbox can put them all
// back into the scene and take them out again. A component that no longer exists is dropped.
class WorldUi final
{
public:
    // Draws the component after DLSS. False when it stays in the scene: the layer is switched
    // off in the debug section, it is full, or its material is missing.
    static bool add(SDK::UWidgetComponent* component, SDK::AActor* host);
    // Puts the component back into the scene and forgets it.
    static void remove(SDK::UWidgetComponent* component);
    // Multiplies the component's colour by tint.RGB and its opacity by tint.A. White by default.
    static void set_tint(SDK::UWidgetComponent* component, const SDK::FLinearColor& tint);
    // Marks the start of an engine frame. Call from on_pre_engine_tick.
    static void begin_frame();
    // Updates the layer once per frame, at the first call after begin_frame. Call for every view
    // from on_post_calculate_stereo_view_offset, after the hands have moved.
    static void update();
    // Forgets the layer and every component. Call at a level change, before they are destroyed.
    static void reset();
    // A checkbox that switches between drawing the components after DLSS and in the scene.
    static void draw_debug();
};
