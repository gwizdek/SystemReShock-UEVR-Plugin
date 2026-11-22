#include "uevr/API.hpp"

#include <string>
#include <vector>

#include "SDK/Engine_classes.hpp"
#include "SDK/UMG_classes.hpp"

#include "world_ui_layer.hpp"
#include "plugin_utils.hpp"

using namespace uevr;
using namespace SDK;

namespace {

constexpr const wchar_t* kMaterialPath = L"/Game/Mods/UI/WorldUi/MAT_PP_WorldUiLayer.MAT_PP_WorldUiLayer";

bool exists(UObject* object) {
    return object != nullptr && API::UObjectHook::exists(reinterpret_cast<API::UObject*>(object));
}

FName make_name(int slot, const wchar_t* suffix) {
    const std::wstring name = L"Panel" + std::to_wstring(slot) + suffix;
    return UKismetStringLibrary::Conv_StringToName(name.c_str());
}

// AddOrUpdateBlendable only keeps the object; the renderer finds the interface from it.
TScriptInterface<IBlendableInterface> as_blendable(UObject* object) {
    TScriptInterface<IBlendableInterface> blendable{};
    blendable.ObjectPointer = object;
    blendable.InterfacePointer = nullptr;
    return blendable;
}

bool holds_layer_material(UPostProcessComponent* post_process, UMaterialInterface* parent) {
    const auto& blendables = post_process->Settings.WeightedBlendables.Array;
    for (int32 i = 0; i < blendables.Num(); ++i) {
        UObject* object = blendables[i].Object;
        if (!exists(object) || !PluginUtils::is_a<UMaterialInstanceDynamic>(object)) continue;
        if (static_cast<UMaterialInstanceDynamic*>(object)->Parent == parent) return true;
    }
    return false;
}

// A layer's post-process component still on the host, from an earlier create or from the plugin
// build before a hot swap, would keep drawing its last planes.
void remove_stale_layers(AActor* host, UMaterialInterface* parent) {
    const TArray<UActorComponent*> components = host->K2_GetComponentsByClass(UPostProcessComponent::StaticClass());
    std::vector<UPostProcessComponent*> stale;
    for (int32 i = 0; i < components.Num(); ++i) {
        auto* post_process = static_cast<UPostProcessComponent*>(components[i]);
        if (exists(post_process) && holds_layer_material(post_process, parent)) stale.push_back(post_process);
    }
    for (UPostProcessComponent* post_process : stale) {
        post_process->K2_DestroyComponent(post_process);
    }
    if (!stale.empty()) {
        API::get()->log_warn("[world_ui_layer][remove_stale_layers] Removed %d old layer(s) from %s", static_cast<int>(stale.size()), host->GetName().c_str());
    }
}

// An unbound post-process component applies to every view, whichever camera the view uses.
UPostProcessComponent* add_post_process(AActor* host) {
    FTransform transform{};
    transform.Rotation.W = 1.f;
    transform.Scale3D = { 1.f, 1.f, 1.f };
    auto* post_process = static_cast<UPostProcessComponent*>(host->AddComponentByClass(UPostProcessComponent::StaticClass(), true, transform, false));
    if (post_process != nullptr) {
        post_process->bUnbound = true;
    }
    return post_process;
}

FVector rotate(const FQuat& q, const FVector& v) {
    const FVector u{ q.X, q.Y, q.Z };
    const FVector t{ 2.f * (u.Y * v.Z - u.Z * v.Y), 2.f * (u.Z * v.X - u.X * v.Z), 2.f * (u.X * v.Y - u.Y * v.X) };
    const FVector c{ u.Y * t.Z - u.Z * t.Y, u.Z * t.X - u.X * t.Z, u.X * t.Y - u.Y * t.X };
    return v + t * q.W + c;
}

FLinearColor as_color(const FVector& v) {
    return { v.X, v.Y, v.Z, 0.f };
}

}

bool WorldUiLayer::create(AActor* host) {
    if (is_created()) {
        destroy();
    }
    auto* parent = static_cast<UMaterialInterface*>(PluginUtils::load_object(kMaterialPath));
    if (parent == nullptr) {
        return false;
    }
    remove_stale_layers(host, parent);
    auto* material = UKismetMaterialLibrary::CreateDynamicMaterialInstance(host, parent, FName(), EMIDCreationFlags::None);
    UPostProcessComponent* post_process = material != nullptr ? add_post_process(host) : nullptr;
    if (post_process == nullptr) {
        API::get()->log_error("[world_ui_layer][create] Cannot create the material instance or the post-process component");
        return false;
    }
    post_process->AddOrUpdateBlendable(as_blendable(material), 1.f);
    m_host = host;
    m_post_process = post_process;
    m_material = material;
    m_enabled = -1;
    make_names();
    API::get()->log_warn("[world_ui_layer][create] Layer created on %s", host->GetName().c_str());
    return true;
}

void WorldUiLayer::make_names() {
    for (int i = 0; i < kSlots; ++i) {
        m_names[i] = { make_name(i, L"Texture"), make_name(i, L"Origin"), make_name(i, L"AxisX"), make_name(i, L"AxisY"), make_name(i, L"Tint") };
    }
}

int WorldUiLayer::add(UWidgetComponent* component) {
    if (!is_created() || component == nullptr) {
        return -1;
    }
    int free_slot = -1;
    for (int i = 0; i < kSlots; ++i) {
        if (m_slots[i].component == component) return i;
        if (m_slots[i].component == nullptr && free_slot < 0) free_slot = i;
    }
    if (free_slot < 0) {
        API::get()->log_error("[world_ui_layer][add] All %d slots are in use, %s stays in the scene", kSlots, component->GetName().c_str());
        return -1;
    }
    Slot& slot = m_slots[free_slot];
    slot = Slot{};
    slot.component = component;
    slot.tick_when_offscreen = component->TickWhenOffscreen;
    component->TickWhenOffscreen = true;
    component->SetVisibleInSceneCaptureOnly(true);
    API::get()->log_warn("[world_ui_layer][add] %s drawn after the upscaler in slot %d", component->GetName().c_str(), free_slot);
    return free_slot;
}

void WorldUiLayer::remove(int slot) {
    if (slot < 0 || slot >= kSlots || m_slots[slot].component == nullptr) {
        return;
    }
    release(slot, true);
}

int WorldUiLayer::find(const UWidgetComponent* component) const {
    if (component == nullptr) {
        return -1;
    }
    for (int i = 0; i < kSlots; ++i) {
        if (m_slots[i].component == component) return i;
    }
    return -1;
}

void WorldUiLayer::set_tint(int slot, const FLinearColor& tint) {
    if (slot < 0 || slot >= kSlots) {
        return;
    }
    m_slots[slot].tint = tint;
    m_slots[slot].written_alpha = -1.f;
}

void WorldUiLayer::update() {
    if (!is_created()) {
        return;
    }
    if (!exists(m_material) || !exists(m_post_process)) {
        API::get()->log_warn("[world_ui_layer][update] Material or post-process component is gone, forgetting the layer");
        forget();
        return;
    }
    bool any_visible = false;
    for (int i = 0; i < kSlots; ++i) {
        if (m_slots[i].component == nullptr) continue;
        if (!exists(m_slots[i].component)) {
            release(i, false);
            continue;
        }
        any_visible = update_slot(i) || any_visible;
    }
    set_enabled(any_visible);
}

// Returns true when the slot is visible.
bool WorldUiLayer::update_slot(int index) {
    const Slot& slot = m_slots[index];
    // A hidden owner actor hides the component too: VRBody::hide_vr_body hides the whole VR body
    // as an actor and leaves the components' own flags as they are.
    const AActor* owner = slot.component->GetOwner();
    const bool owner_hidden = owner != nullptr && owner->bHidden;
    const bool visible = !owner_hidden && slot.component->IsVisible() && !slot.component->bHiddenInGame;
    const float alpha = visible ? slot.tint.A : 0.f;
    write_alpha(index, alpha);
    if (alpha <= 0.f) {
        return false;
    }
    write_texture(index);
    write_plane(index);
    return true;
}

void WorldUiLayer::write_texture(int index) {
    Slot& slot = m_slots[index];
    UTextureRenderTarget2D* texture = slot.component->GetRenderTarget();
    if (texture == slot.texture) {
        return;
    }
    slot.texture = texture;
    m_material->SetTextureParameterValue(m_names[index].texture, texture);
}

// The widget faces the component's +X. Seen from the front, its right edge is towards -Y and its
// top towards +Z, and the pivot is measured from the top-left corner. The centre is therefore
// (pivot - 0.5) of the size from the component's origin along +Y and +Z.
void WorldUiLayer::write_plane(int index) {
    const UWidgetComponent* component = m_slots[index].component;
    const FTransform transform = component->K2_GetComponentToWorld();
    const FVector right = rotate(transform.Rotation, { 0.f, 1.f, 0.f });
    const FVector up = rotate(transform.Rotation, { 0.f, 0.f, 1.f });
    const float width = component->DrawSize.X * transform.Scale3D.Y;
    const float height = component->DrawSize.Y * transform.Scale3D.Z;
    const FVector origin = transform.Translation + right * ((component->Pivot.X - 0.5f) * width) + up * ((component->Pivot.Y - 0.5f) * height);

    m_material->SetVectorParameterValue(m_names[index].origin, as_color(origin));
    m_material->SetVectorParameterValue(m_names[index].axis_x, as_color(right * (-0.5f * width)));
    m_material->SetVectorParameterValue(m_names[index].axis_y, as_color(up * (0.5f * height)));
}

void WorldUiLayer::write_alpha(int index, float alpha) {
    Slot& slot = m_slots[index];
    if (alpha == slot.written_alpha) {
        return;
    }
    slot.written_alpha = alpha;
    m_material->SetVectorParameterValue(m_names[index].tint, { slot.tint.R, slot.tint.G, slot.tint.B, alpha });
}

void WorldUiLayer::set_enabled(bool enabled) {
    const int value = enabled ? 1 : 0;
    if (value == m_enabled) {
        return;
    }
    m_enabled = value;
    m_post_process->bEnabled = enabled;
}

// Frees the slot and hides it in the material. restore puts the component back into the scene.
void WorldUiLayer::release(int index, bool restore) {
    Slot& slot = m_slots[index];
    if (restore && exists(slot.component)) {
        slot.component->SetVisibleInSceneCaptureOnly(false);
        slot.component->TickWhenOffscreen = slot.tick_when_offscreen;
    }
    if (exists(m_material)) {
        m_material->SetVectorParameterValue(m_names[index].tint, { 1.f, 1.f, 1.f, 0.f });
    }
    slot = Slot{};
}

void WorldUiLayer::destroy() {
    if (!is_created()) {
        return;
    }
    for (int i = 0; i < kSlots; ++i) {
        if (m_slots[i].component != nullptr) release(i, true);
    }
    if (exists(m_post_process)) {
        m_post_process->K2_DestroyComponent(m_post_process);
    }
    API::get()->log_warn("[world_ui_layer][destroy] Layer destroyed, its components are drawn in the scene again");
    forget();
}

void WorldUiLayer::forget() {
    m_slots = {};
    m_host = nullptr;
    m_post_process = nullptr;
    m_material = nullptr;
    m_enabled = -1;
}
