#include "uevr/API.hpp"

#include "SDK/Engine_classes.hpp"
#include "SDK/UMG_classes.hpp"
#include "SDK/WIDGET_Minimap_classes.hpp"
#include "SDK/PAWN_Hacker_Implant_classes.hpp"
#include "SDK/COMP_VoxelScanner_classes.hpp"

#include <algorithm>

#include "vr_minimap.hpp"
#include "world_ui.hpp"

using namespace uevr;
using namespace SDK;

namespace {

// The expanded view's ortho width shows 3.2 times the game's 2500 cm. The compact view is half as
// tall, so half the ortho width keeps the same map scale: it shows a cut-out of the expanded view.
constexpr float kExpandedOrthoWidth = 8000.f;
constexpr float kCompactOrthoWidth = kExpandedOrthoWidth * 0.5f;
// At 8000 a texel of a 1024 capture covers 7.8 cm; one of the game's 512 at 2500 covers 4.9 cm.
constexpr int32 kCaptureSize = 1024;
// The widget's layout size and the size it is drawn at: one widget pixel per capture texel.
constexpr float kLayoutSize = 256.f;
constexpr float kDrawSize = 1024.f;
// The expanded minimap's height on the wrist, in cm: twice the VR body's 256 px x 0.03.
constexpr float kExpandedHeight = 15.36f;
// How long the change between the two views takes.
constexpr float kTransitionSeconds = 0.1f;
// MAT_UI_Minimap draws its frame over the first 0.9 of the map mesh in both directions, so the
// frame's centre is at 0.45 while the capture's centre, where the player is, is at 0.5. The
// capture is shifted by the difference, as a share of the capture's width.
constexpr float kFrameCentreShift = 0.05f;
// The far plane of the engine's own ortho capture projection: WORLD_MAX / 8.
constexpr float kCaptureFarPlane = 2097152.f / 8.f;

// Where the component sits, how large it is drawn and how far the map reaches.
struct MinimapView {
    FVector location{};
    float scale{ 0.f };
    float ortho_width{ 0.f };
};

UWidgetComponent* s_component{ nullptr };
UWIDGET_Minimap_C* s_minimap{ nullptr };
UCOMP_VoxelScanner_C* s_scanner{ nullptr };
MinimapView s_compact{};
MinimapView s_expanded{};
// The view shown, from 0 (compact) to 1 (expanded), and the view it moves to.
float s_progress{ 0.f };
float s_target{ 0.f };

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

float lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

// Smoothstep: starts and ends slowly.
MinimapView blend(const MinimapView& a, const MinimapView& b, float t) {
    const float eased = t * t * (3.f - 2.f * t);
    return {
        a.location + (b.location - a.location) * eased,
        lerp(a.scale, b.scale, eased),
        lerp(a.ortho_width, b.ortho_width, eased),
    };
}

void set_billboard_range(AActor* level_actor, const FVector2D& range) {
    if (!exists(level_actor)) return;
    const TArray<UActorComponent*> billboards = level_actor->K2_GetComponentsByClass(UVoxelScannerBillboardComponent::StaticClass());
    for (int32 i = 0; i < billboards.Num(); ++i) {
        static_cast<UVoxelScannerBillboardComponent*>(billboards[i])->OrthoWidthRange = range;
    }
}

// The map icons, the player cursor among them, get their world size from CURVE_AutomapIconScale at
// the ortho width's place in BillboardOrthoWidthMin..Max (3000..12000). Scaling that range with the
// ortho width keeps the place, so an icon covers the same share of the map in both views and keeps
// its size on the wrist. The scanner hands the range to each new billboard component; the existing
// ones have their own copy. At the expanded view's ortho width the game's values apply.
void apply_icon_range(float ortho_width) {
    if (!exists(s_scanner)) return;
    const UCOMP_VoxelScanner_C* defaults = UCOMP_VoxelScanner_C::GetDefaultObj();
    const float factor = ortho_width / kExpandedOrthoWidth;
    const FVector2D range{ defaults->BillboardOrthoWidthMin * factor, defaults->BillboardOrthoWidthMax * factor };
    s_scanner->BillboardOrthoWidthMin = range.X;
    s_scanner->BillboardOrthoWidthMax = range.Y;
    set_billboard_range(s_scanner->PrimaryLevelActor, range);
    set_billboard_range(s_scanner->SecondaryLevelActor, range);
}

FPlane make_plane(float x, float y, float z, float w) {
    FPlane plane{};
    plane.X = x;
    plane.Y = y;
    plane.Z = z;
    plane.W = w;
    return plane;
}

// The scanner moves the capture onto the player every frame, so the capture cannot be moved to
// put the player in the frame's centre. Instead it gets the engine's own ortho projection
// (FReversedZOrthoMatrix with the near plane at 0) plus a shift of the image: left and up by
// kFrameCentreShift of its width, which is twice that in clip space. OrthoWidth stays as the game
// sets it, since the scanner sizes the map icons from it.
void apply_capture_projection(float ortho_width) {
    if (!exists(s_scanner) || !exists(s_scanner->PrimarySceneCaptureComponent)) return;
    USceneCaptureComponent2D* capture = s_scanner->PrimarySceneCaptureComponent;
    const float inverse_half_width = 2.f / ortho_width;
    const float shift = 2.f * kFrameCentreShift;
    capture->CustomProjectionMatrix.XPlane = make_plane(inverse_half_width, 0.f, 0.f, 0.f);
    capture->CustomProjectionMatrix.YPlane = make_plane(0.f, inverse_half_width, 0.f, 0.f);
    capture->CustomProjectionMatrix.ZPlane = make_plane(0.f, 0.f, -1.f / kCaptureFarPlane, 0.f);
    capture->CustomProjectionMatrix.WPlane = make_plane(-shift, shift, 1.f, 1.f);
    capture->bUseCustomProjectionMatrix = true;
}

void apply_view(const MinimapView& view) {
    s_component->SetRelativeScale3D({ s_component->RelativeScale3D.X, view.scale, view.scale });
    s_component->K2_SetRelativeLocation(view.location, false, nullptr, true);
    s_minimap->MinimapOrthoWidth = view.ortho_width;
    apply_icon_range(view.ortho_width);
    apply_capture_projection(view.ortho_width);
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
        s_scanner = neural_hud->Player != nullptr ? neural_hud->Player->COMP_VoxelScanner : nullptr;
        s_progress = 0.f;
        s_target = 0.f;
        component->SetDrawSize({ kDrawSize, kDrawSize });
        apply_layout_scale(minimap);
        apply_view(s_compact);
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
    s_target = expanded ? 1.f : 0.f;
}

void VRMinimap::update(float delta) {
    if (s_component == nullptr || s_progress == s_target) {
        return;
    }
    if (!exists(s_component) || !exists(s_minimap)) {
        reset();
        return;
    }
    const float step = delta / kTransitionSeconds;
    s_progress = s_target > s_progress ? std::min(s_progress + step, s_target) : std::max(s_progress - step, s_target);
    apply_view(blend(s_compact, s_expanded, s_progress));
}

void VRMinimap::reset() {
    s_component = nullptr;
    s_minimap = nullptr;
    s_scanner = nullptr;
    s_progress = 0.f;
    s_target = 0.f;
}
