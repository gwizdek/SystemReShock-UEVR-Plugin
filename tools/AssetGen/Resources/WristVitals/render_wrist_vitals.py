"""Renders a wrist vitals SVG (wrist_vitals.svg, or a Figma export of it) into two flipbooks and
a preview.

Usage: render_wrist_vitals.py [svg] [out_dir]

Both default to this script's folder and wrist_vitals.svg in it. The output names follow the
SVG's name: wrist_vitals.svg gives T_WristVitalsHealth.png, T_WristVitalsEnergy.png and
wrist_vitals_preview.png; wrist_vitals_radial.svg gives T_WristVitalsRadialHealth.png,
T_WristVitalsRadialEnergy.png and wrist_vitals_radial_preview.png.

The SVG must be 256 x 256 and hold, per ring (health, energy), shapes or groups with the ids
<ring>-seg00 .. <ring>-seg23 and <ring>-icon. Figma writes layer names as ids when "Include id
attribute" is on in the SVG export settings. Each segment is rendered alone with resvg; its
alpha is the segment's mask, minus the icon's.

Each atlas is 5 x 5 frames of 256 x 256 px. Frame k (0..23) has 24 - k lit segments, frame 24
is empty. Segment p maps to the game's chevron i = 23 - p, so colours come from the game's
T_VitalBarHealth / T_VitalBarEnergy (palette.json). RGB is the emissive colour premultiplied
over black, A is coverage (glow included).
"""
import copy
import json
import os
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

import cv2
import numpy as np

FRAME = 256
SS = 4                      # masks are rendered at FRAME * SS
GRID = 5
SEGMENTS = 24
SPENT_DIM = 0.5             # spent segments are this much darker than in the game's bar
PALETTES = {'health': 'T_VitalBarHealth', 'energy': 'T_VitalBarEnergy'}
SHAPES = {'path', 'rect', 'polygon', 'polyline', 'circle', 'ellipse', 'line'}
NOT_DRAWN = {'defs', 'clipPath', 'mask', 'pattern', 'linearGradient', 'radialGradient'}


def local(tag):
    return tag.rsplit('}', 1)[-1]


def show_only(node, target, inside=False):
    """Hides every drawn shape except those in the element with the id target, which turn white."""
    if local(node.tag) in NOT_DRAWN:
        return
    inside = inside or node.get('id') == target
    if local(node.tag) in SHAPES:
        node.attrib.pop('style', None)
        if inside:
            node.set('fill', '#ffffff')
            node.set('stroke', 'none')
        else:
            node.set('display', 'none')
    for child in node:
        show_only(child, target, inside)


def render_mask(tree, target, work):
    doc = copy.deepcopy(tree.getroot())
    show_only(doc, target)
    svg, png = os.path.join(work, 'mask.svg'), os.path.join(work, 'mask.png')
    ET.ElementTree(doc).write(svg, encoding='utf-8', xml_declaration=True)
    subprocess.run(['resvg', svg, png, '-w', str(FRAME * SS)], check=True)
    mask = cv2.imread(png, cv2.IMREAD_UNCHANGED)[..., 3].astype(np.float64) / 255
    if not mask.any():
        raise SystemExit(f'{target}: nothing drawn; is the id in the SVG?')
    return mask


def ring_masks(tree, ring, work):
    icon = render_mask(tree, f'{ring}-icon', work)
    return [render_mask(tree, f'{ring}-seg{p:02d}', work) * (1 - icon) for p in range(SEGMENTS)]


def segment_colours(table, frame):
    """Base colour of each segment p for a frame, from the game's chevron colours."""
    colours = np.zeros((SEGMENTS, 3))
    for p in range(SEGMENTS):
        i = SEGMENTS - 1 - p
        if frame < SEGMENTS and i == frame:
            src = table[frame][min(i + 1, SEGMENTS - 1)] if i < SEGMENTS - 1 else table[frame - 1][i - 1]
        else:
            src = table[frame][i]
        colour = np.array(src) / 255.0
        colours[p] = colour * SPENT_DIM if i < frame else colour
    return colours


def render_frame(masks, table, frame):
    colours = segment_colours(table, frame)
    rgb = sum(m[..., None] * c for m, c in zip(masks, colours))
    alpha = np.clip(sum(masks), 0, 1)
    if frame < SEGMENTS:
        lead_p = SEGMENTS - 1 - frame
        lead, base = masks[lead_p], colours[lead_p]
        # The game draws the current chevron almost white with a faint glow in the bar colour:
        # about a quarter of the colour next to it, gone within 16 px (measured in its flipbook).
        rgb = rgb + lead[..., None] * (base * 0.15 + 0.85 - base)
        glow = np.clip(cv2.GaussianBlur(lead, (0, 0), 4.0 * SS) * 0.6, 0, 0.3)
        rgb = rgb + glow[..., None] * base * (1 - alpha[..., None])
        alpha = np.maximum(alpha, glow)
    rgb = cv2.resize(rgb, (FRAME, FRAME), interpolation=cv2.INTER_AREA)
    alpha = cv2.resize(alpha, (FRAME, FRAME), interpolation=cv2.INTER_AREA)
    return np.clip(rgb, 0, 1), np.clip(alpha, 0, 1)


def build_atlas(ring, masks, table, out_dir, set_name):
    atlas = np.zeros((FRAME * GRID, FRAME * GRID, 4))
    frames = []
    for frame in range(SEGMENTS + 1):
        rgb, a = render_frame(masks, table, frame)
        r, c = divmod(frame, GRID)
        atlas[r * FRAME:(r + 1) * FRAME, c * FRAME:(c + 1) * FRAME] = np.dstack([rgb, a])
        frames.append((rgb, a))
    bgra = (atlas[..., [2, 1, 0, 3]] * 255 + 0.5).astype(np.uint8)
    cv2.imwrite(os.path.join(out_dir, f'T_{set_name}{ring.capitalize()}.png'), bgra)
    return frames


def write_preview(frames, path):
    def tile(hf, ef):
        e_rgb, _ = frames['energy'][ef]
        h_rgb, h_a = frames['health'][hf]
        return (np.clip(h_rgb + e_rgb * (1 - h_a[..., None]), 0, 1)[..., ::-1] * 255).astype(np.uint8)

    pairs = [(0, 0), (4, 10), (10, 3), (14, 18), (20, 6), (23, 23), (24, 12), (24, 24)]
    tiles = [tile(hf, ef) for hf, ef in pairs]
    cv2.imwrite(path, np.vstack([np.hstack(tiles[:4]), np.hstack(tiles[4:])]))


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    svg = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, 'wrist_vitals.svg')
    tree = ET.parse(svg)
    out_dir = sys.argv[2] if len(sys.argv) > 2 else here
    stem = os.path.splitext(os.path.basename(svg))[0]
    set_name = ''.join(word.capitalize() for word in stem.split('_'))
    palette = json.load(open(os.path.join(here, 'palette.json'), encoding='utf-8'))
    frames = {}
    with tempfile.TemporaryDirectory() as work:
        for ring, name in PALETTES.items():
            frames[ring] = build_atlas(ring, ring_masks(tree, ring, work), palette[name], out_dir, set_name)
    write_preview(frames, os.path.join(out_dir, f'{stem}_preview.png'))


if __name__ == '__main__':
    main()
