#include "uevr/API.hpp"

#include "SDK/Engine_classes.hpp"
#include "SDK/UMG_classes.hpp"
#include "SDK/WIDGET_Minimap_classes.hpp"
#include "SDK/PAWN_Hacker_Implant_classes.hpp"
#include "SDK/COMP_VoxelScanner_classes.hpp"

#include "vr_minimap.hpp"
#include "world_ui.hpp"

using namespace uevr;
using namespace SDK;

namespace {

// The game's ortho width, 2500 cm, shown in the compact view. The expanded view's 8000 shows 3.2
// times the distance.
constexpr float kCompactOrthoWidth = 2500.f;
constexpr float kExpandedOrthoWidth = 8000.f;
// At 8000 a texel of a 1024 capture covers 7.8 cm; one of the game's 512 at 2500 covers 4.9 cm.
constexpr int32 kCaptureSize = 1024;
// The widget's layout size and the size it is drawn at: one widget pixel per capture texel.
constexpr float kLayoutSize = 256.f;
constexpr float kDrawSize = 1024.f;
// The expanded minimap's height on the wrist, in cm: twice the VR body's 256 px x 0.03.
constexpr float kExpandedHeight = 15.36f;

// Where the component sits, how large it is drawn and how far the map reaches.
struct MinimapView {
    FVector location{};
    float scale{ 0.f };
    float ortho_width{ 0.f };
};

UWidgetComponent* s_component{ nullptr };
UWIDGET_Minimap_C* s_minimap{ nullptr };
MinimapView s_compact{};
MinimapView s_expanded{};
// -1 until the first set_expanded after apply, then 0 or 1.
int s_expanded_state{ -1 };

bool exists(UObject* object) {
    return object != nullptr && API::UObjectHook::exists(reinterpret_cast<API::UObject*>(object));
}

// Scales the fixed-pixel layout up to the draw size, from the top-left corner.
void apply_layout_scale(UWIDGET_Minimap_C* minimap) {
    const float scale = kDrawSize / kLayoutSize;
    minimap->PANEL_Mainpanel->SetRenderTransformPivot({ 0.f, 0.f });
    minimap->PANEL_Mainpanel->SetRenderScale({ scale, scale });
}

// Both views from the component's own placement in _BP_VRBody: the compact view keeps its place
// and size, the expanded view is kExpandedHeight tall with the bottom edge in the same place. With
// the pivot in the centre (0.5, 0.5), the centre moves along the widget's up axis by half the change
// in height. Returns false when the component was already changed, so its placement is not the
// Blueprint's any more.
bool measure_views(UWidgetComponent* component) {
    const FVector2D draw_size = component->GetDrawSize();
    if (draw_size.X == kDrawSize) {
        return false;
    }
    const float height = draw_size.Y * component->RelativeScale3D.Z;
    const FVector up = UKismetMathLibrary::GetUpVector(component->RelativeRotation);
    s_compact = { component->RelativeLocation, height / kDrawSize, kCompactOrthoWidth };
    s_expanded = { component->RelativeLocation + up * ((kExpandedHeight - height) * 0.5f), kExpandedHeight / kDrawSize, kExpandedOrthoWidth };
    return true;
}

void apply_view(const MinimapView& view) {
    s_component->SetRelativeScale3D({ s_component->RelativeScale3D.X, view.scale, view.scale });
    s_component->K2_SetRelativeLocation(view.location, false, nullptr, true);
    s_minimap->MinimapOrthoWidth = view.ortho_width;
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
        if (component != s_component && !measure_views(component)) {
            API::get()->log_error("[vr_minimap][apply] %s was changed before, its views are unknown", component->GetName().c_str());
            return;
        }
        s_component = component;
        s_minimap = minimap;
        s_expanded_state = -1;
        component->SetDrawSize({ kDrawSize, kDrawSize });
        apply_layout_scale(minimap);
        set_expanded(false);
        // The world UI layer lives on the player pawn, which a plugin hot swap keeps.
        WorldUi::add(component, neural_hud->Player);

        UTextureRenderTarget2D* target = capture_target(neural_hud);
        if (target == nullptr) {
            API::get()->log_error("[vr_minimap][apply] Voxel scanner render target not found");
            return;
        }
        apply_capture_size(target);
        API::get()->log_warn("[vr_minimap][apply] Draw size %.0f, capture %d, ortho width %.0f / %.0f", kDrawSize, kCaptureSize, kCompactOrthoWidth, kExpandedOrthoWidth);
    }
    catch (...) {
        API::get()->log_error("[vr_minimap][apply] Exception");
    }
}

void VRMinimap::set_expanded(bool expanded) {
    const int state = expanded ? 1 : 0;
    if (state == s_expanded_state || s_component == nullptr) {
        return;
    }
    if (!exists(s_component) || !exists(s_minimap)) {
        reset();
        return;
    }
    s_expanded_state = state;
    apply_view(expanded ? s_expanded : s_compact);
}

void VRMinimap::reset() {
    s_component = nullptr;
    s_minimap = nullptr;
    s_expanded_state = -1;
}
