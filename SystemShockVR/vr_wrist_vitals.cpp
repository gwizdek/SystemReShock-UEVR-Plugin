#include "uevr/API.hpp"

#include "SDK/Engine_classes.hpp"
#include "SDK/AttributeSystem_classes.hpp"
#include "SDK/COMP_AttribManager_classes.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "vr_wrist_vitals.hpp"
#include "plugin_utils.hpp"

using namespace uevr;
using namespace SDK;

namespace {

// Translucent: the opaque variant, which writes depth and motion vectors, showed flickering speckle
// over the rings in the headset (not in the desktop view).
constexpr const wchar_t* kMaterialPath = L"/Game/Mods/UI/WristVitals/MAT_WristVitals_Translucent.MAT_WristVitals_Translucent";
// Every variant of the rings material starts with this name.
constexpr const char* kMaterialPrefix = "MAT_WristVitals";
// The engine's 100 x 100 cm plane, facing +Z, with UV (0, 0) at its -X, -Y corner.
constexpr const wchar_t* kPlanePath = L"/Engine/BasicShapes/Plane.Plane";
// The plane's place on the reader's screen, relative to MediaReaderMesh: 3.4 x 2.8 cm, with the
// rings clear of the two red LED triangles. The texture's right is +X and its down is +Y. Set by
// hand in the running game.
constexpr FVector kScreenLocation{ 0.006f, -0.416f, 1.08f };
constexpr FRotator kScreenRotation{ 0.f, 0.f, 0.f };
constexpr FVector kScreenScale{ 0.034f, 0.028f, 1.f };
// The rings' Brightness; at 1 they bloom into each other in the dark station.
constexpr float kBrightness = 0.35f;
// The reader material's flipbook (the TriOp logo, or a message) is replaced by this texture, so
// it does not show through the rings.
constexpr const wchar_t* kBlankScreenPath = L"/Engine/EngineResources/Black.Black";
// The pawn's attributes the rings show, as the game's HUD reads them.
constexpr const wchar_t* kHealthPath = L"/Game/Blueprints/Attributes/ATTRIB_Health.ATTRIB_Health";
constexpr const wchar_t* kEnergyPath = L"/Game/Blueprints/Attributes/ATTRIB_Energy.ATTRIB_Energy";
// The flipbooks have 25 frames: frame k lights 24 - k segments, frame 24 none.
constexpr int kSegments = 24;

UStaticMeshComponent* g_screen = nullptr;
UMaterialInstanceDynamic* g_material = nullptr;
int g_health_frame = -1;
int g_energy_frame = -1;
UTexture* g_blank = nullptr;
UAttributeDef* g_health = nullptr;
UAttributeDef* g_energy = nullptr;
// Set when making the plane failed; the next level change tries again.
bool g_failed = false;

bool exists(UObject* object) {
    return object != nullptr && API::UObjectHook::exists(reinterpret_cast<API::UObject*>(object));
}

// Any value above 0 lights at least one segment.
int frame_of(float ratio) {
    if (!(ratio > 0.f)) return kSegments;
    const int lit = static_cast<int>(std::ceil(std::min(ratio, 1.f) * kSegments));
    return kSegments - std::max(lit, 1);
}

bool shows_rings(UPrimitiveComponent* component) {
    UMaterialInterface* material = component->GetMaterial(0);
    if (!exists(material) || !PluginUtils::is_a<UMaterialInstanceDynamic>(material)) return false;
    UMaterialInterface* parent = static_cast<UMaterialInstanceDynamic*>(material)->Parent;
    return exists(parent) && parent->GetName().rfind(kMaterialPrefix, 0) == 0;
}

// A plane still on the reader from the plugin build before a hot swap would cover the new one.
void remove_stale_screens(UStaticMeshComponent* reader) {
    TArray<USceneComponent*> children;
    reader->GetChildrenComponents(false, &children);
    std::vector<UStaticMeshComponent*> stale;
    for (int32 i = 0; i < children.Num(); ++i) {
        USceneComponent* child = children[i];
        if (!exists(child) || !PluginUtils::is_a<UStaticMeshComponent>(child)) continue;
        if (shows_rings(static_cast<UStaticMeshComponent*>(child))) stale.push_back(static_cast<UStaticMeshComponent*>(child));
    }
    for (UStaticMeshComponent* screen : stale) {
        screen->K2_DestroyComponent(screen);
    }
    if (!stale.empty()) {
        API::get()->log_warn("[vr_wrist_vitals][remove_stale_screens] Removed %d old plane(s)", static_cast<int>(stale.size()));
    }
}

FTransform screen_transform() {
    return UKismetMathLibrary::MakeTransform(kScreenLocation, kScreenRotation, kScreenScale);
}

UStaticMeshComponent* add_plane(AActor* owner, UStaticMeshComponent* reader, UStaticMesh* plane) {
    auto* screen = static_cast<UStaticMeshComponent*>(owner->AddComponentByClass(UStaticMeshComponent::StaticClass(), true, FTransform{}, false));
    if (screen == nullptr) return nullptr;
    screen->SetStaticMesh(plane);
    screen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    screen->SetCastShadow(false);
    screen->K2_AttachToComponent(reader, FName(), EAttachmentRule::KeepRelative, EAttachmentRule::KeepRelative, EAttachmentRule::KeepRelative, false);
    screen->K2_SetRelativeTransform(screen_transform(), false, nullptr, false);
    return screen;
}

bool create_screen(APAWN_Hacker_Implant_C* pawn, UStaticMeshComponent* reader) {
    auto* parent = static_cast<UMaterialInterface*>(PluginUtils::load_object(kMaterialPath));
    auto* plane = static_cast<UStaticMesh*>(PluginUtils::load_object(kPlanePath));
    if (parent == nullptr || plane == nullptr) {
        API::get()->log_error("[vr_wrist_vitals][create_screen] Cannot load the material or the plane");
        return false;
    }
    remove_stale_screens(reader);
    UStaticMeshComponent* screen = add_plane(pawn, reader, plane);
    UMaterialInstanceDynamic* material = screen != nullptr ? screen->CreateDynamicMaterialInstance(0, parent, FName()) : nullptr;
    if (material == nullptr) {
        API::get()->log_error("[vr_wrist_vitals][create_screen] Cannot create the plane or its material instance");
        return false;
    }
    material->SetScalarParameterValue(UKismetStringLibrary::Conv_StringToName(L"Brightness"), kBrightness);
    g_blank = static_cast<UTexture*>(PluginUtils::load_object(kBlankScreenPath));
    g_health = static_cast<UAttributeDef*>(PluginUtils::load_object(kHealthPath));
    g_energy = static_cast<UAttributeDef*>(PluginUtils::load_object(kEnergyPath));
    g_screen = screen;
    g_material = material;
    g_health_frame = -1;
    g_energy_frame = -1;
    API::get()->log_warn("[vr_wrist_vitals][create_screen] Rings placed on the wrist device");
    return true;
}

// The game gives the reader its material when the player gets the data reader and may change the
// flipbook later, so this is checked every tick. A plain material gets a dynamic instance first.
void blank_reader_screen(UStaticMeshComponent* reader) {
    static const FName flipbook = UKismetStringLibrary::Conv_StringToName(L"FlipbookTexture");
    if (!exists(g_blank)) return;
    UMaterialInterface* material = reader->GetMaterial(0);
    if (!exists(material)) return;
    UMaterialInstanceDynamic* instance = PluginUtils::is_a<UMaterialInstanceDynamic>(material)
        ? static_cast<UMaterialInstanceDynamic*>(material)
        : reader->CreateDynamicMaterialInstance(0, material, FName());
    if (instance == nullptr || instance->K2_GetTextureParameterValue(flipbook) == g_blank) return;
    instance->SetTextureParameterValue(flipbook, g_blank);
}

// The attribute's value over its maximum, as the HUD computes it; -1 when the pawn has no such
// attribute yet.
float ratio_of(APAWN_Hacker_Implant_C* pawn, UAttributeDef* attribute) {
    UCOMP_AttribManager_C* manager = pawn->COMP_AttribManager;
    if (!exists(manager) || !exists(attribute)) return -1.f;
    UAttribInstance* instance = manager->GetAttribInstance(attribute);
    if (!exists(instance)) return -1.f;
    const float max = instance->GetMaxValue();
    return max > 0.f ? instance->GetValue() / max : 0.f;
}

void set_frame(const wchar_t* parameter, float ratio, int& shown) {
    if (ratio < 0.f) return;
    const int frame = frame_of(ratio);
    if (frame == shown) return;
    g_material->SetScalarParameterValue(UKismetStringLibrary::Conv_StringToName(parameter), static_cast<float>(frame));
    shown = frame;
}

}

void VRWristVitals::update(APAWN_Hacker_Implant_C* pawn) {
    try {
        if (!exists(pawn)) return;
        UStaticMeshComponent* reader = pawn->MediaReaderMesh;
        if (!exists(reader) || reader->StaticMesh == nullptr) return;
        if (!exists(g_screen) || !exists(g_material)) {
            g_screen = nullptr;
            if (g_failed) return;
            g_failed = !create_screen(pawn, reader);
            if (g_failed) return;
        }
        blank_reader_screen(reader);
        // Every tick, so a new plane shows the pawn's values at once; the material only changes
        // when a frame does.
        set_frame(L"HealthFrame", ratio_of(pawn, g_health), g_health_frame);
        set_frame(L"EnergyFrame", ratio_of(pawn, g_energy), g_energy_frame);
    }
    catch (...) {
        API::get()->log_error("[vr_wrist_vitals][update] Exception");
    }
}

void VRWristVitals::reset() {
    g_screen = nullptr;
    g_material = nullptr;
    g_blank = nullptr;
    g_health = nullptr;
    g_energy = nullptr;
    g_health_frame = -1;
    g_energy_frame = -1;
    g_failed = false;
}
