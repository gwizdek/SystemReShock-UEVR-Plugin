#pragma once

#include "SDK/WIDGET_PlayerHUD_classes.hpp"

#include "BridgeSDK/_BP_VRBody_classes.hpp"

// The wrist minimap has two views. The compact view has the place, size and map scale of the
// game's minimap; the expanded view, shown while the left trigger is held, is twice as tall with
// the bottom edge in the same place and shows 3.2 times the distance. Both draw the widget at
// 1024 px from a 1024 px capture, and the world UI layer (WorldUi) draws it after DLSS.
//
// The game's WIDGET_Minimap sets the voxel scanner capture's OrthoWidth from its
// MinimapOrthoWidth every tick and captures into RT_Minimap, which MAT_UI_Minimap samples
// directly (it has no texture parameter). The widget is laid out in fixed pixels, about
// 256 x 256 from the top-left corner, so a larger draw size alone only adds empty space.
class VRMinimap final
{
public:
    // Call after the VR body's MinimapWidgetComponent shows the neural HUD's minimap. Each
    // setting is applied only once per object, so a second call changes nothing.
    static void apply(SDK::A_BP_VRBody_C* vr_body, SDK::UWIDGET_PlayerHUD_C* neural_hud);
    // Shows the expanded or the compact view. Does nothing when the view does not change.
    static void set_expanded(bool expanded);
    // Forgets the component. Call at a level change, before it is destroyed.
    static void reset();
};
