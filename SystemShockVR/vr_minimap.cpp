#include "uevr/API.hpp"

#include "SDK/Engine_classes.hpp"
#include "SDK/UMG_classes.hpp"
#include "SDK/WIDGET_Minimap_classes.hpp"
#include "SDK/PAWN_Hacker_Implant_classes.hpp"
#include "SDK/COMP_VoxelScanner_classes.hpp"

#include "imgui/imgui.h"

#include "vr_minimap.hpp"
#include "world_ui.hpp"

using namespace uevr;
using namespace SDK;

namespace {

// The game uses 2500 cm. 8000 shows 3.2 times the distance.
constexpr float kOrthoWidth = 8000.f;
// At that ortho width a texel of a 1024 capture covers 7.8 cm; one of the game's 512 covers 4.9 cm.
constexpr int32 kCaptureSize = 1024;
// The widget's layout size and the size it is drawn at: one widget pixel per capture texel.
constexpr float kLayoutSize = 256.f;
constexpr float kDrawSize = 1024.f;
// The height of the minimap on the wrist, in cm: twice the VR body's 256 px x 0.03.
constexpr float kWorldHeight = 15.36f;

// False draws the widget in the scene, as the game does, for comparison.
bool s_use_panel = true;
// The minimap's slot in the shared world UI layer, or -1.
int s_slot{ -1 };
// What the last apply used, for adding the minimap again from draw_debug. The layer lives on the
// player pawn, which a plugin hot swap keeps.
UWidgetComponent* s_component{ nullptr };
AActor* s_host{ nullptr };

bool exists(UObject* object) {
    return object != nullptr && API::UObjectHook::exists(reinterpret_cast<API::UObject*>(object));
}

void apply_ortho_width(UWIDGET_Minimap_C* minimap) {
    minimap->MinimapOrthoWidth = kOrthoWidth;
}

// Scales the fixed-pixel layout up to the draw size, from the top-left corner.
void apply_layout_scale(UWIDGET_Minimap_C* minimap) {
    const float scale = kDrawSize / kLayoutSize;
    minimap->PANEL_Mainpanel->SetRenderTransformPivot({ 0.f, 0.f });
    minimap->PANEL_Mainpanel->SetRenderScale({ scale, scale });
}

// Draws the widget at kDrawSize and makes it kWorldHeight tall, keeping its bottom edge in place.
// With the pivot in the centre (0.5, 0.5), the centre moves along the widget's up axis by half the
// change in height.
void apply_component_size(UWidgetComponent* component) {
    const FVector2D draw_size = component->GetDrawSize();
    if (draw_size.X == kDrawSize) {
        return;
    }
    const FVector scale = component->RelativeScale3D;
    const float old_height = draw_size.Y * scale.Z;
    const FVector up = UKismetMathLibrary::GetUpVector(component->RelativeRotation);
    const FVector location = component->RelativeLocation + up * ((kWorldHeight - old_height) * 0.5f);
    const float new_scale = kWorldHeight / kDrawSize;

    component->SetDrawSize({ kDrawSize, kDrawSize });
    component->SetRelativeScale3D({ scale.X, new_scale, new_scale });
    component->K2_SetRelativeLocation(location, false, nullptr, true);
}

void attach_panel(UWidgetComponent* component, UWIDGET_PlayerHUD_C* neural_hud) {
    if (s_slot >= 0 && component != s_component) {
        WorldUi::remove(s_slot);
        s_slot = -1;
    }
    s_component = component;
    s_host = neural_hud->Player;
    if (s_host == nullptr) {
        API::get()->log_error("[vr_minimap][attach_panel] Player pawn not found");
        return;
    }
    if (s_use_panel) {
        s_slot = WorldUi::add(s_component, s_host);
    }
}

UTextureRenderTarget2D* capture_target(UWIDGET_PlayerHUD_C* neural_hud) {
    APAWN_Hacker_Implant_C* player = neural_hud->Player;
    if (player == nullptr || player->COMP_VoxelScanner == nullptr) {
        return nullptr;
    }
    return player->COMP_VoxelScanner->PrimaryRenderTarget;
}

// The engine has no Blueprint function that resizes a render target in this build. The native
// code of CanvasRenderTarget2D.UpdateResource only makes a virtual UpdateResource() call on the
// object it gets (in the Steam exe: P_FINISH, then jmp [vtable+2D0h]). Called on a plain
// TextureRenderTarget2D, it runs that class's UpdateResource, which rebuilds the texture at
// SizeX x SizeY.
void apply_capture_size(UTextureRenderTarget2D* target) {
    if (target->SizeX == kCaptureSize && target->SizeY == kCaptureSize) {
        return;
    }
    static UFunction* update_resource = UCanvasRenderTarget2D::StaticClass()->GetFunction("CanvasRenderTarget2D", "UpdateResource");
    if (update_resource == nullptr) {
        API::get()->log_error("[vr_minimap][apply_capture_size] CanvasRenderTarget2D.UpdateResource not found");
        return;
    }
    target->SizeX = kCaptureSize;
    target->SizeY = kCaptureSize;
    target->ProcessEvent(update_resource, nullptr);
    API::get()->log_warn("[vr_minimap][apply_capture_size] %s resized to %d x %d", target->GetName().c_str(), kCaptureSize, kCaptureSize);
}

}

void VRMinimap::apply(A_BP_VRBody_C* vr_body, UWIDGET_PlayerHUD_C* neural_hud) {
    try {
        UWIDGET_Minimap_C* minimap = neural_hud != nullptr ? neural_hud->WIDGET_Minimap : nullptr;
        UWidgetComponent* component = vr_body != nullptr ? vr_body->MinimapWidgetComponent() : nullptr;
        if (minimap == nullptr || component == nullptr) {
            API::get()->log_error("[vr_minimap][apply] Missing minimap widget or component (widget=0x%p component=0x%p)", minimap, component);
            return;
        }
        apply_ortho_width(minimap);
        apply_layout_scale(minimap);
        apply_component_size(component);
        attach_panel(component, neural_hud);

        UTextureRenderTarget2D* target = capture_target(neural_hud);
        if (target == nullptr) {
            API::get()->log_error("[vr_minimap][apply] Voxel scanner render target not found");
            return;
        }
        apply_capture_size(target);
        API::get()->log_warn("[vr_minimap][apply] Ortho width %.0f, draw size %.0f, capture %d", kOrthoWidth, kDrawSize, kCaptureSize);
    }
    catch (...) {
        API::get()->log_error("[vr_minimap][apply] Exception");
    }
}

void VRMinimap::reset() {
    s_slot = -1;
    s_component = nullptr;
    s_host = nullptr;
}

void VRMinimap::draw_debug() {
    if (!ImGui::Checkbox("Minimap after DLSS (post-process panel)", &s_use_panel)) {
        return;
    }
    if (!s_use_panel) {
        WorldUi::remove(s_slot);
        s_slot = -1;
        return;
    }
    if (exists(s_component) && exists(s_host)) {
        s_slot = WorldUi::add(s_component, s_host);
    }
}
