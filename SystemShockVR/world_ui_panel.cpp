#include "uevr/API.hpp"

#include <vector>

#include "SDK/Engine_classes.hpp"
#include "SDK/UMG_classes.hpp"

#include "world_ui_panel.hpp"
#include "plugin_utils.hpp"

using namespace uevr;
using namespace SDK;

namespace {

constexpr const wchar_t* kMaterialPath = L"/Game/Mods/UI/WorldUi/MAT_PP_WorldUiPanel.MAT_PP_WorldUiPanel";

bool exists(UObject* object) {
    return object != nullptr && API::UObjectHook::exists(reinterpret_cast<API::UObject*>(object));
}

FName param(const wchar_t* name) {
    return UKismetStringLibrary::Conv_StringToName(name);
}

// AddOrUpdateBlendable only keeps the object; the renderer finds the interface from it.
TScriptInterface<IBlendableInterface> as_blendable(UObject* object) {
    TScriptInterface<IBlendableInterface> blendable{};
    blendable.ObjectPointer = object;
    blendable.InterfacePointer = nullptr;
    return blendable;
}

bool holds_panel_material(UPostProcessComponent* post_process, UMaterialInterface* parent) {
    const auto& blendables = post_process->Settings.WeightedBlendables.Array;
    for (int32 i = 0; i < blendables.Num(); ++i) {
        UObject* object = blendables[i].Object;
        if (!exists(object) || !PluginUtils::is_a<UMaterialInstanceDynamic>(object)) continue;
        if (static_cast<UMaterialInstanceDynamic*>(object)->Parent == parent) return true;
    }
    return false;
}

// A panel's post-process component still on the host, from an earlier attach or from the plugin
// build before a hot swap, would keep drawing its last plane.
void remove_stale_panels(AActor* host, UMaterialInterface* parent) {
    const TArray<UActorComponent*> components = host->K2_GetComponentsByClass(UPostProcessComponent::StaticClass());
    std::vector<UPostProcessComponent*> stale;
    for (int32 i = 0; i < components.Num(); ++i) {
        auto* post_process = static_cast<UPostProcessComponent*>(components[i]);
        if (exists(post_process) && holds_panel_material(post_process, parent)) stale.push_back(post_process);
    }
    for (UPostProcessComponent* post_process : stale) {
        post_process->K2_DestroyComponent(post_process);
    }
    if (!stale.empty()) {
        API::get()->log_warn("[world_ui_panel][remove_stale_panels] Removed %d old panel(s) from %s", static_cast<int>(stale.size()), host->GetName().c_str());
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
        post_process->bEnabled = true;
    }
    return post_process;
}

}

bool WorldUiPanel::attach(UWidgetComponent* component, AActor* host) {
    if (is_attached()) {
        detach();
    }
    auto* parent = static_cast<UMaterialInterface*>(PluginUtils::load_object(kMaterialPath));
    if (parent == nullptr) {
        return false;
    }
    remove_stale_panels(host, parent);
    auto* material = UKismetMaterialLibrary::CreateDynamicMaterialInstance(component, parent, FName(), EMIDCreationFlags::None);
    UPostProcessComponent* post_process = material != nullptr ? add_post_process(host) : nullptr;
    if (post_process == nullptr) {
        API::get()->log_error("[world_ui_panel][attach] Cannot create the material instance or the post-process component");
        return false;
    }
    m_component = component;
    m_post_process = post_process;
    m_material = material;
    m_texture = nullptr;
    m_visible = -1;
    m_tick_when_offscreen = component->TickWhenOffscreen;

    post_process->AddOrUpdateBlendable(as_blendable(material), 1.f);
    component->TickWhenOffscreen = true;
    component->SetVisibleInSceneCaptureOnly(true);
    update();
    API::get()->log_warn("[world_ui_panel][attach] %s drawn after the upscaler", component->GetName().c_str());
    return true;
}

void WorldUiPanel::update() {
    if (!is_attached()) {
        return;
    }
    if (!exists(m_component) || !exists(m_material)) {
        API::get()->log_warn("[world_ui_panel][update] Component or material is gone, forgetting the panel");
        forget();
        return;
    }
    update_texture();
    update_plane();
    update_visibility();
}

void WorldUiPanel::update_texture() {
    UTextureRenderTarget2D* texture = m_component->GetRenderTarget();
    if (texture == m_texture) {
        return;
    }
    m_texture = texture;
    m_material->SetTextureParameterValue(param(L"PanelTexture"), texture);
}

// The widget faces the component's +X. Seen from the front, its right edge is towards -Y.
void WorldUiPanel::update_plane() {
    const FVector2D size = m_component->GetDrawSize();
    const FVector scale = m_component->K2_GetComponentScale();
    const FVector origin = m_component->K2_GetComponentLocation();
    const FVector axis_x = m_component->GetRightVector() * (-0.5f * size.X * scale.Y);
    const FVector axis_y = m_component->GetUpVector() * (0.5f * size.Y * scale.Z);

    m_material->SetVectorParameterValue(param(L"PanelOrigin"), { origin.X, origin.Y, origin.Z, 0.f });
    m_material->SetVectorParameterValue(param(L"PanelAxisX"), { axis_x.X, axis_x.Y, axis_x.Z, 0.f });
    m_material->SetVectorParameterValue(param(L"PanelAxisY"), { axis_y.X, axis_y.Y, axis_y.Z, 0.f });
}

void WorldUiPanel::update_visibility() {
    const int visible = m_component->IsVisible() && !m_component->bHiddenInGame ? 1 : 0;
    if (visible == m_visible) {
        return;
    }
    m_visible = visible;
    m_material->SetScalarParameterValue(param(L"Opacity"), static_cast<float>(visible));
}

void WorldUiPanel::detach() {
    if (!is_attached()) {
        return;
    }
    if (exists(m_post_process)) {
        m_post_process->K2_DestroyComponent(m_post_process);
    }
    if (exists(m_component)) {
        m_component->SetVisibleInSceneCaptureOnly(false);
        m_component->TickWhenOffscreen = m_tick_when_offscreen;
    }
    API::get()->log_warn("[world_ui_panel][detach] Panel drawn in the scene again");
    forget();
}

void WorldUiPanel::forget() {
    m_component = nullptr;
    m_post_process = nullptr;
    m_material = nullptr;
    m_texture = nullptr;
    m_visible = -1;
}
