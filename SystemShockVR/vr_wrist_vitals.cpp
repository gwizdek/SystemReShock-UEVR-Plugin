#include "uevr/API.hpp"

#include "SDK/Engine_classes.hpp"
#include "SDK/AttributeSystem_classes.hpp"
#include "SDK/COMP_AttribManager_classes.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "vr_wrist_vitals.hpp"
#include "plugin_utils.hpp"
#include "vr_settings.hpp"

using namespace uevr;
using namespace SDK;

namespace {

constexpr const wchar_t* kMaterialPath = L"/Game/Mods/UI/WristVitals/MAT_WristVitals.MAT_WristVitals";
// Every rings material a plugin build has used starts with this name.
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
// The reader material's flipbook (the TriOp logo, or a message) moves to the rings' centre and is
// replaced on the reader by this texture, so it does not show through the rings.
constexpr const wchar_t* kBlankScreenPath = L"/Engine/EngineResources/Black.Black";
// The reader material's default flipbook, shown until the game sets another one.
constexpr const wchar_t* kLogoPath = L"/Game/Art/Flipbooks/Textures/FB_TriopLogo-Sheet.FB_TriopLogo-Sheet";
// The incoming-message flipbook, and how long it stays in the centre after the game starts it.
// The game never takes it off again, so the time ends it.
constexpr const wchar_t* kMessagePath = L"/Game/Art/Interactables/Pickups/Hardware/DataReader/Textures/Texture_DataReader_IncomingMessage.Texture_DataReader_IncomingMessage";
constexpr float kMessageSeconds = 6.f;
// The flipbooks of each Vital Bars Style, by the setting's index: Worm (the material's own) and
// Radial. Both have the same frame layout, so only the two atlas textures change.
constexpr const wchar_t* kStyleAtlases[][2] = {
    { L"/Game/Mods/UI/WristVitals/T_WristVitalsHealth.T_WristVitalsHealth",
      L"/Game/Mods/UI/WristVitals/T_WristVitalsEnergy.T_WristVitalsEnergy" },
    { L"/Game/Mods/UI/WristVitals/T_WristVitalsRadialHealth.T_WristVitalsRadialHealth",
      L"/Game/Mods/UI/WristVitals/T_WristVitalsRadialEnergy.T_WristVitalsRadialEnergy" },
};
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
UTexture* g_logo = nullptr;
UTexture* g_message = nullptr;
// The style the material shows; -1 until the first tick sets it.
int g_style = -1;
UAttributeDef* g_health = nullptr;
UAttributeDef* g_energy = nullptr;
// Set when making the plane failed; the next level change tries again.
bool g_failed = false;

// The flipbook the game plays on the reader's screen, as it sets it on the reader's material: the
// logo, or the incoming message (HARDWARE_DataReader's OnIncomingTransmission).
struct ReaderFlipbook {
    UTexture* texture = nullptr;
    float columns = 0.f;
    float rows = 0.f;
    float speed = 0.f;
    float start = 0.f;

    bool operator==(const ReaderFlipbook& other) const {
        return texture == other.texture && columns == other.columns && rows == other.rows &&
            speed == other.speed && start == other.start;
    }
};

// What the rings' centre shows, and the last flipbook texture the game set on the reader.
ReaderFlipbook g_centre{};
UTexture* g_game_flipbook = nullptr;

FName name_of(const wchar_t* name) {
    return UKismetStringLibrary::Conv_StringToName(name);
}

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
    g_logo = static_cast<UTexture*>(PluginUtils::load_object(kLogoPath));
    g_message = static_cast<UTexture*>(PluginUtils::load_object(kMessagePath));
    g_health = static_cast<UAttributeDef*>(PluginUtils::load_object(kHealthPath));
    g_energy = static_cast<UAttributeDef*>(PluginUtils::load_object(kEnergyPath));
    g_screen = screen;
    g_material = material;
    g_health_frame = -1;
    g_energy_frame = -1;
    g_centre = {};
    g_style = -1;
    API::get()->log_warn("[vr_wrist_vitals][create_screen] Rings placed on the wrist device");
    return true;
}

// The reader's dynamic material instance; a plain material gets one first. The game's
// OnIncomingTransmission asks for one too and then gets this same instance.
UMaterialInstanceDynamic* reader_instance(UStaticMeshComponent* reader) {
    UMaterialInterface* material = reader->GetMaterial(0);
    if (!exists(material)) return nullptr;
    if (PluginUtils::is_a<UMaterialInstanceDynamic>(material)) return static_cast<UMaterialInstanceDynamic*>(material);
    return reader->CreateDynamicMaterialInstance(0, material, FName());
}

// The flipbook values the game set on a reader material, with the given texture.
ReaderFlipbook read_flipbook(UMaterialInstanceDynamic* instance, UTexture* texture) {
    ReaderFlipbook flipbook;
    flipbook.texture = texture;
    flipbook.columns = instance->K2_GetScalarParameterValue(name_of(L"FlipbookNumColumns"));
    flipbook.rows = instance->K2_GetScalarParameterValue(name_of(L"FlipbookNumRows"));
    flipbook.speed = instance->K2_GetScalarParameterValue(name_of(L"Flipbook Speed"));
    flipbook.start = instance->K2_GetScalarParameterValue(name_of(L"StartTime"));
    return flipbook;
}

// Reads the game's flipbook from the reader's material. A texture the game has set is taken off
// the reader, whose screen stays black, and kept for the centre.
ReaderFlipbook take_reader_flipbook(UMaterialInstanceDynamic* instance) {
    static const FName texture = name_of(L"FlipbookTexture");
    UTexture* current = instance->K2_GetTextureParameterValue(texture);
    if (exists(current) && current != g_blank) {
        g_game_flipbook = current;
        instance->SetTextureParameterValue(texture, g_blank);
    }
    return read_flipbook(instance, exists(g_game_flipbook) ? g_game_flipbook : g_logo);
}

// The incoming message while it is new. HARDWARE_DataReader's OnIncomingTransmission puts it on the
// material of the pawn's display mesh, which is WeaponMesh: in the flat game the reader is held
// there during the transmission animation, in VR it is usually the weapon. Empty otherwise.
ReaderFlipbook incoming_message(APAWN_Hacker_Implant_C* pawn) {
    USkeletalMeshComponent* mesh = nullptr;
    pawn->GetDisplayMeshComponent(&mesh);
    if (!exists(mesh) || !exists(g_message)) return {};
    UMaterialInterface* material = mesh->GetMaterial(0);
    if (!exists(material) || !PluginUtils::is_a<UMaterialInstanceDynamic>(material)) return {};
    auto* instance = static_cast<UMaterialInstanceDynamic*>(material);
    if (instance->K2_GetTextureParameterValue(name_of(L"FlipbookTexture")) != g_message) return {};
    ReaderFlipbook message = read_flipbook(instance, g_message);
    if (UKismetSystemLibrary::GetGameTimeInSeconds(pawn) - message.start > kMessageSeconds) return {};
    return message;
}

// A cell's width over its height.
float cell_aspect(const ReaderFlipbook& flipbook) {
    if (!PluginUtils::is_a<UTexture2D>(flipbook.texture) || flipbook.columns <= 0.f || flipbook.rows <= 0.f) return 1.f;
    auto* texture = static_cast<UTexture2D*>(flipbook.texture);
    const float height = texture->Blueprint_GetSizeY() / flipbook.rows;
    return height > 0.f ? texture->Blueprint_GetSizeX() / flipbook.columns / height : 1.f;
}

void show_in_centre(const ReaderFlipbook& flipbook) {
    if (flipbook == g_centre || !exists(flipbook.texture)) return;
    g_material->SetTextureParameterValue(name_of(L"CentreTexture"), flipbook.texture);
    g_material->SetScalarParameterValue(name_of(L"CentreColumns"), flipbook.columns);
    g_material->SetScalarParameterValue(name_of(L"CentreRows"), flipbook.rows);
    g_material->SetScalarParameterValue(name_of(L"CentreSpeed"), flipbook.speed);
    g_material->SetScalarParameterValue(name_of(L"CentreStartTime"), flipbook.start);
    g_material->SetScalarParameterValue(name_of(L"CentreAspect"), cell_aspect(flipbook));
    g_centre = flipbook;
}

// The game gives the reader its material when the player gets the data reader and plays the
// message on the display mesh when one comes in, so this runs every tick. A new message wins over
// the reader's own flipbook.
void move_reader_screen_to_centre(APAWN_Hacker_Implant_C* pawn, UStaticMeshComponent* reader) {
    if (!exists(g_blank)) return;
    UMaterialInstanceDynamic* instance = reader_instance(reader);
    if (instance == nullptr) return;
    const ReaderFlipbook reader_flipbook = take_reader_flipbook(instance);
    const ReaderFlipbook message = incoming_message(pawn);
    show_in_centre(message.texture != nullptr ? message : reader_flipbook);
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

// Puts the flipbooks of the chosen Vital Bars Style on the material. Runs every tick, so Apply on
// the options page shows at once; the material only changes when the style does.
void apply_style() {
    const int style = VRSettings::vital_bars_style();
    if (style == g_style) return;
    g_style = style;
    auto* health = static_cast<UTexture*>(PluginUtils::load_object(kStyleAtlases[style][0]));
    auto* energy = static_cast<UTexture*>(PluginUtils::load_object(kStyleAtlases[style][1]));
    if (health == nullptr || energy == nullptr) {
        API::get()->log_error("[vr_wrist_vitals][apply_style] Flipbooks of style %d not found", style);
        return;
    }
    g_material->SetTextureParameterValue(name_of(L"HealthAtlas"), health);
    g_material->SetTextureParameterValue(name_of(L"EnergyAtlas"), energy);
    API::get()->log_warn("[vr_wrist_vitals][apply_style] Vital bars style %d", style);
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
        move_reader_screen_to_centre(pawn, reader);
        apply_style();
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
    g_logo = nullptr;
    g_message = nullptr;
    g_style = -1;
    g_game_flipbook = nullptr;
    g_centre = {};
    g_health = nullptr;
    g_energy = nullptr;
    g_health_frame = -1;
    g_energy_frame = -1;
    g_failed = false;
}
