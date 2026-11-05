# Wrist vitals rings

The health and energy rings on the wrist device's screen. Health is the outer ring and energy
the inner ring. Each ring has 24 segments, one for each chevron of the game's vital bars.

There are two sets with the same flipbook layout, so one can replace the other: Worm (the
chevrons) and Radial (pieces of octagons). The player picks one with Vital Bars Style on the
VR options page; the plugin then puts that set's flipbooks on the rings' material.

## Files

| File | What it is |
|---|---|
| `wrist_vitals.svg` | The design. 256 × 256 units, one unit per texture pixel. |
| `build_wrist_svg.py` | Writes `wrist_vitals.svg` from the ring sizes at the top of the script. |
| `render_wrist_vitals.py` | Renders the SVG into the two flipbooks and the preview. |
| `palette.json` | The colour of every chevron in every frame of the game's `T_VitalBarHealth` and `T_VitalBarEnergy`. |
| `T_WristVitalsHealth.png`, `T_WristVitalsEnergy.png` | The Worm set's flipbooks. The `WristVitals` generator imports them; they are the material's defaults. |
| `wrist_vitals_preview.png` | Eight health and energy combinations, to check the result. |
| `wrist_vitals_radial.svg`, `build_wrist_radial_svg.py` | The radial set's design and the script that writes it. |
| `T_WristVitalsRadialHealth.png`, `T_WristVitalsRadialEnergy.png`, `wrist_vitals_radial_preview.png` | The radial set's flipbooks and preview. The `WristVitals` generator imports the flipbooks. |

## The design

Every piece is a chevron: a V notch at the back and a V tip at the front, with 45 degree
edges. Each side of a ring has 5 chevrons. A corner piece is a chevron bent round the corner:
its notch tip is at the corner, its front tip is one band width into the next side, its inner
edge goes through the band's inner corner, and its outer corner is cut. Segment 0 is the tag
at the top-right with the icon (a plus for health, a lightning bolt for energy). The segments
then go counter-clockwise: the top, the top-left corner, the left, and so on. The last chevron
of the right side stops one gap below the tag.

In the radial set, both rings are bands of the same width between octagons scaled about the
centre. 24 rays from the centre cut each band into pieces: 4 on each straight side and 2 on
each diagonal side. Segment 0 holds the icon and sits just left of the top centre. The segments
go counter-clockwise from there, so segment 23, just right of the top centre, goes dark first
and the dark pieces spread clockwise.

In both SVGs, segment p of a ring is the shape with the id `health-seg<pp>` or `energy-seg<pp>`
(p = 00 to 23), and the icon is `health-icon` or `energy-icon`. The shapes are the final
shapes: the space between them is the gap.

## Changing the design

Change the sizes in `build_wrist_svg.py` or `build_wrist_radial_svg.py` and run it, or edit
the SVG in Figma:

1. Drag the SVG onto the Figma canvas. Each shape becomes a layer named after its id.
2. Edit the shapes. Keep the layer names and the 256 × 256 frame.
3. Export the frame as SVG with "Include 'id' attribute" turned on, and save it over the
   SVG it came from.

Then render and import:

```powershell
python tools\AssetGen\Resources\WristVitals\render_wrist_vitals.py
.\tools\AssetGen\GenerateAssets.ps1 -Only WristVitals -Overwrite
```

The renderer names its output after the SVG: `wrist_vitals_radial.svg` gives
`T_WristVitalsRadialHealth.png`, `T_WristVitalsRadialEnergy.png` and
`wrist_vitals_radial_preview.png`. Without an argument it renders `wrist_vitals.svg`.

The renderer needs Python with `numpy` and `opencv-python`, and `resvg` on the `PATH`. It
renders each segment alone with `resvg` and uses its alpha as the segment's mask, so the
renderer works with any shape and any layer order.

## The flipbooks

Each flipbook is a 5 × 5 atlas of 256 × 256 frames, 1280 × 1280 px. Frame k (0 to 24) is the
cell in column k % 5 and row k / 5, and has 24 − k lit segments. Frame 24 is the empty ring.
For a value from 0 to 1 the frame is 24 − ceil(value × 24), so any value above 0 lights at
least one segment.

The colours are the game's. Segment p gets the colour of the game's chevron 23 − p in the same
frame, so health is green, then orange, then red, and energy is blue. Spent segments are half
as bright as in the game's bar. The current segment is almost white with a faint glow in the
ring's colour, as in the game.

RGB is the colour already multiplied by alpha (as if drawn over black), and A is coverage. A
material draws health over energy as `health.rgb + energy.rgb × (1 − health.a)`.
