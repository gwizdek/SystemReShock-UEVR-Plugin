# World UI panels drawn after DLSS

A widget component in the world, such as the minimap on the wrist, is part of the scene. DLSS
renders it at the lower render resolution and rebuilds it over several frames. Widget materials
are translucent and write no motion vectors, so a panel that moves with the hand smears, and its
text is soft. The world UI layer draws widget components after DLSS instead. It draws the wrist
minimap and the item selector's ten hotbar slots, 11 of its 12 slots.

## How it works

One post-process material, `/Game/Mods/UI/WorldUi/MAT_PP_WorldUiLayer` in the Core pak, draws up
to 12 panels. Its blend location is `BL_AfterTonemapping`, which runs after the temporal upscaler
at output resolution. The material runs once for each eye view, with that eye's camera, and draws
all panels in that one pass. The cost is one full-screen pass per eye, however many panels are in
the layer.

For each pixel, the material builds the eye ray once. For every visible panel it intersects the
ray with the panel's plane and samples the widget component's render target at the hit point.
It drops a hit where the scene is closer to the camera than the panel, so a hand in front of a
panel covers it. It then sorts the remaining hits by distance and blends them over the image from
far to near, so overlapping panels cover each other correctly.

The ray is built from the `ScreenPosition` node's `ViewportUV` and the view's `ScreenToWorld`
matrix, and the scene distance from the `SceneDepth` scene texture. The `WorldPosition` node
cannot be used: after DLSS the pass runs at output resolution, but the view's `SvPosition`
transforms still describe the render resolution, so `WorldPosition` gives every pixel the ray of
another pixel. A panel then looks skewed, moves with the head and has wrong stereo. With DLSS off
the two resolutions are the same and `WorldPosition` works. `ViewportUV` is measured in the pass's
own output viewport, and `ScreenToWorld` does not depend on resolution.

The view matrices carry the upscaler's sub-pixel jitter. The material adds
`TemporalAAJitter` times `JitterScale` to the screen position to remove it.

A widget component in the layer keeps drawing its widget into its own render target, but it is
no longer drawn in the scene:

- `SetVisibleInSceneCaptureOnly(true)` keeps it out of the main view. No scene capture shows it.
- `TickWhenOffscreen` is set, so the component keeps updating its render target although no
  view draws it.

The component's own material is not used, so its tint (`SetTintColorAndOpacity`), its two-sided
setting and any replacement material have no effect. `WorldUi::set_tint` sets a tint for the
component instead. The layer draws in the colours after tonemapping, with no exposure or bloom
after it, so a widget looks dimmer than in the scene. A tint below 1 makes it darker, and a tint
above 1 brightens it. The item selector draws its slots with tint 1.6 and the hovered slot with
2.0 (`vr_item_selector.cpp`); the minimap keeps tint 1.

## Material parameters

The parameters of slot N (0 to 11):

| Parameter | Default | Meaning |
|---|---|---|
| `PanelNTexture` | engine default texture | The widget component's render target (`GetRenderTarget`). |
| `PanelNOrigin` | 0 | The panel's centre in world space. |
| `PanelNAxisX` | 0 | From the centre to the panel's right edge, as seen from the front. |
| `PanelNAxisY` | 0 | From the centre to the panel's top edge. |
| `PanelNTint` | (1, 1, 1, 0) | RGB multiplies the panel's colour, A is its opacity. 0 skips the slot. |

The plugin sets all of them. The layer-wide parameters keep their defaults:

| Parameter | Default | Meaning |
|---|---|---|
| `DepthBias` | 1 | How far, in cm, the scene may be in front of a panel before it hides the panel. |
| `JitterScale` | 1 | How much of the upscaler's jitter the ray removes. Try 0 or -1 if a panel shimmers. |
| `PanelGamma` | 1/2.2 | The render targets are sampled as linear colour; this encodes them again for the image after tonemapping. |
| `PanelBrightness` | 1 | A multiplier on every panel's colour. |

They can be changed on the live material instance with the UEVR MCP tools.

## Source

| Part | File |
|---|---|
| The material | `tools\AssetGen\Source\AssetGen\Private\WorldUiGen\WorldUiGen.cpp`, generator `WorldUi` (`GenerateAssets.ps1 -Only WorldUi`) |
| One layer: create, add, remove, update | `SystemShockVR\world_ui_layer.cpp` (`WorldUiLayer`) |
| The shared layer every client uses | `SystemShockVR\world_ui.cpp` (`WorldUi`) |
| The clients | `SystemShockVR\vr_minimap.cpp` (`VRMinimap`), `SystemShockVR\vr_item_selector.cpp` (`VRItemSelector`) |

The number of slots, 12, is set twice: `WorldUiSlots` in the generator and `WorldUiLayer::kSlots`
in the plugin. Change both together.

### Using it for a widget component

A client calls `WorldUi::add(component, host)` once the component shows its widget, with the
player pawn as the host. It returns false when the component stays in the scene: the layer is
switched off in the debug section, all slots are in use, or the material is missing. The
component itself is the handle for `WorldUi::remove` and `WorldUi::set_tint`. The plugin calls
`WorldUi::update`, `WorldUi::begin_frame` and `WorldUi::reset` for all clients.

`WorldUi` remembers every added component and its tint. At a level change `WorldUi::reset`
forgets them, and the clients add their new components again. A component that no longer exists
is dropped.

The layer follows the component: its position, size (`DrawSize` and scale), pivot, render target
and visibility (`IsVisible` and `bHiddenInGame`). Hiding the component hides its panel.

### What the layer does

`WorldUiLayer::create` creates a dynamic instance of the material and an unbound
`PostProcessComponent` on the host actor, and adds the instance to the component's blendables
(`AddOrUpdateBlendable`). An unbound component applies to every view. The player pawn's
`PlayerCamera` cannot hold the material: it is not active in VR, and the view does not use its
post-process settings.

Before it adds its component, `create` destroys every post-process component on the host that
holds an instance of the layer material. A component left there by the plugin build before a hot
swap would otherwise keep drawing its last planes. The pawn outlives a hot swap, so the next
build finds it.

`WorldUiLayer::update` runs in `on_post_calculate_stereo_view_offset`, after the hands have moved
for the frame and before the view is rendered, once per frame (`WorldUi::begin_frame` in
`on_pre_engine_tick` marks a new frame). For each visible slot it writes the panel's centre, axes
and render target. It switches the post-process component off while no slot is visible, so the
pass costs nothing then.

The ImGui window's debug section has a checkbox, "World UI after DLSS (post-process layer)". It
moves every component between the layer and the scene, for comparison.

When the material is missing from the Core pak, `create` logs `[plugin_utils][load_object] Not
found` and every component stays in the scene.

## Limits

- The layer is one full-screen pass per eye while any panel is visible. Each visible panel adds a
  few instructions per pixel and one texture sample where it is hit.
- The scene depth is at render resolution, so the edge where an object covers a panel is a little
  jagged.
- Translucent objects write no depth and cannot cover a panel.
- A panel is as sharp as UEVR's eye render target, not as sharp as an OpenXR quad layer, which
  the compositor samples at display resolution.
