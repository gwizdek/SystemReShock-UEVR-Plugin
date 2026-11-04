#pragma once

#include "SDK/CoreUObject_structs.hpp"

namespace SDK {
class AActor;
class UWidgetComponent;
}

// The shared world UI layer. Every widget component that should be drawn after DLSS goes into
// this one WorldUiLayer, so together they cost one post-process pass. The first add creates the
// layer on the given host (the player pawn); an add with another host moves the layer there.
class WorldUi final
{
public:
    // Returns the component's slot, or -1 when it stays in the scene (layer full or material missing).
    static int add(SDK::UWidgetComponent* component, SDK::AActor* host);
    static void remove(int slot);
    static void set_tint(int slot, const SDK::FLinearColor& tint);
    // Marks the start of an engine frame. Call from on_pre_engine_tick.
    static void begin_frame();
    // Updates the layer once per frame, at the first call after begin_frame. Call for every view
    // from on_post_calculate_stereo_view_offset, after the hands have moved.
    static void update();
    // Drops the layer's objects. Call at a level change, before they are destroyed.
    static void reset();
};
