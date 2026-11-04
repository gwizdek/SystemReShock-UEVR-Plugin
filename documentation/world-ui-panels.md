# World UI panels drawn after DLSS

A widget component in the world, such as the minimap on the wrist, is part of the scene. DLSS
renders it at the lower render resolution and rebuilds it over several frames. Widget materials
are translucent and write no motion vectors, so a panel that moves with the hand smears, and its
text is soft. A world UI panel draws the widget after DLSS instead. The minimap is the only panel
that uses it today.

## How it works

The panel is drawn by a post-process material, `/Game/Mods/UI/WorldUi/MAT_PP_WorldUiPanel` in
the Core pak. Its blend location is `BL_AfterTonemapping`, which runs after the temporal upscaler
at output resolution. The material runs once for each eye view, with that eye's camera.

For each pixel, the material builds the eye ray, intersects it with the panel's plane, samples
the widget component's render target at the hit point and blends it over the image. Where the
scene is closer to the camera than the panel, the panel is hidden, so a hand in front of the
panel covers it.

The ray is built from the `ScreenPosition` node's `ViewportUV` and the view's `ScreenToWorld`
matrix, and the scene distance from the `SceneDepth` scene texture. The `WorldPosition` node
cannot be used: after DLSS the pass runs at output resolution, but the view's `SvPosition`
transforms still describe the render resolution, so `WorldPosition` gives every pixel the ray of
another pixel. The panel then looks skewed, moves with the head and has wrong stereo. With DLSS
off the two resolutions are the same and `WorldPosition` works. `ViewportUV` is measured in the
pass's own output viewport, and `ScreenToWorld` does not depend on resolution.

The view matrices carry the upscaler's sub-pixel jitter. The material adds
`TemporalAAJitter` times `JitterScale` to the screen position to remove it.

The widget component keeps drawing its widget into its own render target, but it is no longer
drawn in the scene:

- `SetVisibleInSceneCaptureOnly(true)` keeps it out of the main view. No scene capture shows it.
- `TickWhenOffscreen` is set, so the component keeps updating its render target although no
  view draws it.

## Material parameters

| Parameter | Default | Set by | Meaning |
|---|---|---|---|
| `PanelTexture` | engine default texture | plugin | The widget component's render target (`GetRenderTarget`). |
| `PanelOrigin` | 0 | plugin, every view | The panel's centre in world space. |
| `PanelAxisX` | 0 | plugin, every view | From the centre to the panel's right edge, as seen from the front. |
| `PanelAxisY` | 0 | plugin, every view | From the centre to the panel's top edge. |
| `Opacity` | 0 | plugin | 1 while the component is visible and not hidden in game, else 0. |
| `DepthBias` | 1 | material | How far, in cm, the scene may be in front of the panel before it hides the panel. |
| `JitterScale` | 1 | material | How much of the upscaler's jitter the ray removes. Try 0 or -1 if the panel shimmers. |
| `PanelGamma` | 1/2.2 | material | The render target is sampled as linear colour; this encodes it again for the image after tonemapping. |
| `PanelBrightness` | 1 | material | A multiplier on the panel's colour. |

With the default zero axes and opacity, the material draws nothing. `DepthBias`, `JitterScale`,
`PanelGamma` and `PanelBrightness` can be changed on the live material instance with the UEVR MCP
tools.

## Source

| Part | File |
|---|---|
| The material | `tools\AssetGen\Source\AssetGen\Private\WorldUiGen\WorldUiGen.cpp`, generator `WorldUi` (`GenerateAssets.ps1 -Only WorldUi`) |
| One panel: attach, update, detach | `SystemShockVR\world_ui_panel.cpp` (`WorldUiPanel`) |
| The minimap's panel | `SystemShockVR\vr_minimap.cpp` (`VRMinimap`) |

`WorldUiPanel::attach` creates a dynamic instance of the material and an unbound
`PostProcessComponent` on a host actor, adds the instance to the component's blendables
(`AddOrUpdateBlendable`) and takes the widget component out of the scene. The minimap's host is
the player pawn. An unbound component applies to every view. The player pawn's `PlayerCamera`
cannot hold the material: it is not active in VR, and the view does not use its post-process
settings.

Before it adds a component, `attach` destroys every post-process component on the host that
holds an instance of the panel material. A component left there by the plugin build before a hot
swap would otherwise keep drawing its last plane. The pawn outlives a hot swap, so the next
build finds it.

`WorldUiPanel::update` runs in `on_post_calculate_stereo_view_offset`, after the hands have
moved for the frame and before the view is rendered. It copies the component's centre, axes,
render target and visibility to the material. The panel's pivot must be its centre (0.5, 0.5).

The ImGui window's debug section has a checkbox, "Minimap after DLSS (post-process panel)". It
switches the minimap between the panel and the game's widget in the scene, for comparison.

When the material is missing from the Core pak, `attach` logs
`[plugin_utils][load_object] Not found` and the minimap stays in the scene.

## Limits

- Each panel is a full-screen pass for each eye. The cost is small, but it grows with the number
  of panels.
- The scene depth is at render resolution, so the edge where an object covers the panel is a
  little jagged.
- Translucent objects write no depth and cannot cover a panel.
- The panel is as sharp as UEVR's eye render target, not as sharp as an OpenXR quad layer, which
  the compositor samples at display resolution.
