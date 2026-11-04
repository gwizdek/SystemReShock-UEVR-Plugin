#pragma once

#include "SDK/WIDGET_PlayerHUD_classes.hpp"

#include "BridgeSDK/_BP_VRBody_classes.hpp"

// The wrist minimap shows 3.2 times the game's distance, at twice the game's size on the wrist and
// with a capture of twice the resolution. It is drawn after DLSS by the world UI layer (WorldUi).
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
};
