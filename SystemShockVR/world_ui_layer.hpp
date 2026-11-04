#pragma once

#include <array>

#include "SDK/CoreUObject_structs.hpp"

namespace SDK {
class AActor;
class UMaterialInstanceDynamic;
class UPostProcessComponent;
class UTextureRenderTarget2D;
class UWidgetComponent;
}

// Draws up to kSlots widget components with the world UI post-process material
// (MAT_PP_WorldUiLayer in the Core pak, made by tools\AssetGen WorldUiGen) instead of in the scene,
// so DLSS does not blur or smear them. The material runs after the upscaler, once per eye view, in
// one pass for all slots: it intersects each pixel's eye ray with every visible panel, hides a panel
// where the scene is closer, and blends the panels from far to near.
//
// The layer is an unbound post-process component with one material instance on a host actor. It
// is switched off while no slot is visible, so it then costs nothing. A widget component in a slot
// stays visible to the engine, so it keeps drawing its widget into its render target, but it is
// drawn only in scene captures, and no capture shows it. Its own material (tint, two-sided) is not
// used; set_tint replaces the tint.
class WorldUiLayer final
{
public:
    // Must match WorldUiSlots in tools\AssetGen\Source\AssetGen\Private\WorldUiGen\WorldUiGen.cpp.
    static constexpr int kSlots = 12;

    // Adds the post-process component and the material instance to the host. The host should
    // outlive a plugin hot swap, so the next build finds and removes the old layer. False when the
    // material cannot be loaded.
    bool create(SDK::AActor* host);
    // Takes the component out of the scene and draws it in a free slot. Returns the slot, the
    // component's slot when it already has one, or -1 when the layer is full or not created.
    int add(SDK::UWidgetComponent* component);
    // Puts the slot's component back into the scene and frees the slot.
    void remove(int slot);
    // The component's slot, or -1.
    int find(const SDK::UWidgetComponent* component) const;
    // Multiplies the slot's colour by tint.RGB and its opacity by tint.A. White by default.
    void set_tint(int slot, const SDK::FLinearColor& tint);
    // Copies each visible slot's plane, render target and opacity to the material. Call after the
    // components have moved for the frame and before the view is rendered.
    void update();
    // Puts every component back into the scene and destroys the post-process component.
    void destroy();
    // Drops the pointers without touching the objects. Call when their level is gone.
    void forget();
    bool is_created() const { return m_material != nullptr; }
    SDK::AActor* host() const { return m_host; }

private:
    struct Slot {
        SDK::UWidgetComponent* component{ nullptr };
        SDK::UTextureRenderTarget2D* texture{ nullptr };
        SDK::FLinearColor tint{ 1.f, 1.f, 1.f, 1.f };
        // The opacity last written to the material; -1 forces the next write.
        float written_alpha{ -1.f };
        // The component's TickWhenOffscreen before add, restored by remove.
        bool tick_when_offscreen{ false };
    };
    struct SlotNames {
        SDK::FName texture;
        SDK::FName origin;
        SDK::FName axis_x;
        SDK::FName axis_y;
        SDK::FName tint;
    };

    void make_names();
    bool update_slot(int index);
    void write_texture(int index);
    void write_plane(int index);
    void write_alpha(int index, float alpha);
    void set_enabled(bool enabled);
    void release(int index, bool restore);

    std::array<Slot, kSlots> m_slots{};
    std::array<SlotNames, kSlots> m_names{};
    SDK::AActor* m_host{ nullptr };
    SDK::UPostProcessComponent* m_post_process{ nullptr };
    SDK::UMaterialInstanceDynamic* m_material{ nullptr };
    // -1 until the first update, then 0 or 1.
    int m_enabled{ -1 };
};
