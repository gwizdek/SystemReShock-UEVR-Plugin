#pragma once

namespace SDK {
class AActor;
class UMaterialInstanceDynamic;
class UPostProcessComponent;
class UTextureRenderTarget2D;
class UWidgetComponent;
}

// Draws a widget component with the world UI post-process material (MAT_PP_WorldUiPanel in the
// Core pak, made by tools\AssetGen WorldUiGen) instead of in the scene, so DLSS does not blur or
// smear it. The material runs after the upscaler, once per eye view, intersects each pixel's eye
// ray with the panel's plane, and hides the panel where the scene is closer.
//
// The component stays visible to the engine, so it keeps drawing its widget into its render
// target, but it is drawn only in scene captures, and no capture shows it. The panel's pivot must
// be its centre (0.5, 0.5).
class WorldUiPanel final
{
public:
    // Adds an unbound post-process component with a material instance for the widget component
    // to the host actor, and takes the widget component out of the scene. The host should outlive
    // a plugin hot swap, so the next build finds and removes the old panel. False when the
    // material cannot be loaded.
    bool attach(SDK::UWidgetComponent* component, SDK::AActor* host);
    // Copies the component's plane, render target and visibility to the material. Call after the
    // component has moved for this frame and before the view is rendered.
    void update();
    // Puts the component back into the scene and destroys the post-process component.
    void detach();
    // Drops the pointers without touching the objects. Call when their level is gone.
    void forget();
    bool is_attached() const { return m_material != nullptr; }

private:
    void update_texture();
    void update_plane();
    void update_visibility();

    SDK::UWidgetComponent* m_component{ nullptr };
    SDK::UPostProcessComponent* m_post_process{ nullptr };
    SDK::UMaterialInstanceDynamic* m_material{ nullptr };
    SDK::UTextureRenderTarget2D* m_texture{ nullptr };
    // The component's TickWhenOffscreen before attach, restored by detach.
    bool m_tick_when_offscreen{ false };
    // -1 until the first update, then 0 or 1.
    int m_visible{ -1 };
};
