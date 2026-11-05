"""Builds the radial variant of the wrist vitals rings as an SVG (wrist_vitals_radial.svg).

The SVG has the same layout as wrist_vitals.svg: 256 x 256 units, a group per ring (health,
energy), the segments <ring>-seg00 .. <ring>-seg23 and <ring>-icon. render_wrist_vitals.py turns
it into T_WristVitalsRadialHealth.png and T_WristVitalsRadialEnergy.png, which have the frame
layout of the chevron set, so the two sets can be swapped.

Both rings are bands between octagons scaled about the centre, the same thickness on the
straight sides. 24 rays from the centre cut each band into 24 pieces: 4 on each straight side,
2 on each diagonal side. Segment 0 holds the icon and sits just left of the top centre; the
segments then go counter-clockwise on screen, so segment 23, just right of the top centre, is
the first to go dark and the dark pieces spread clockwise.
"""
import math
import os
import sys

import numpy as np

from build_wrist_svg import BOLT, FRAME, PLUS, inset, path_d

GAP = 2.6                   # width of the lines between pieces and between the rings
HALF = 120.5                # half size of the outer octagon, as the chevron set's outer edge
WIDTH = 31.0                # band width of each ring on the straight sides
CORNER = 0.68               # half length of a straight side over the octagon's half size
COLOURS = {'health': '#00e664', 'energy': '#0050c8'}
ICONS = {'health': PLUS, 'energy': BOLT}


def octagon_points(a):
    """The 24 points where the rays cut the octagon of half size a, clockwise on screen from the
    top centre."""
    c = CORNER * a
    d = (a + c) / 2
    side = [(x, -a) for x in (0, c / 2, c)] + [(d, -d)]
    side += [(a, y) for y in (-c, -c / 2, 0, c / 2, c)] + [(d, d)]
    side += [(x, a) for x in (c, c / 2, 0, -c / 2, -c)] + [(-d, d)]
    side += [(-a, y) for y in (c, c / 2, 0, -c / 2, -c)] + [(-d, -d)]
    side += [(x, -a) for x in (-c, -c / 2)]
    return [np.array([FRAME / 2 + x, FRAME / 2 + y]) for x, y in side]


def ring_pieces(outer, inner, outer_gap, inner_gap):
    """The 24 pieces of the band between two octagons, by segment number."""
    o, i = octagon_points(outer), octagon_points(inner)
    g = GAP / 2
    pieces = [None] * 24
    for j in range(24):
        k = (j + 1) % 24
        quad = [o[j], o[k], i[k], i[j]]
        pieces[23 - j] = inset(quad, [outer_gap, g, inner_gap, g])
    return pieces


def ring_group(name, pieces):
    colour = COLOURS[name]
    lines = [f'  <g id="{name}">']
    for p, poly in enumerate(pieces):
        lines.append(f'    <path id="{name}-seg{p:02d}" fill="{colour}" d="{path_d(poly)}"/>')
    centre = np.mean(pieces[0], axis=0)
    lines.append(f'    <path id="{name}-icon" fill="#000000" d="{path_d(np.array(ICONS[name]) + centre)}"/>')
    lines.append('  </g>')
    return lines


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), 'wrist_vitals_radial.svg')
    shared = HALF - WIDTH - GAP / 2
    rings = {
        'energy': ring_pieces(shared, shared - GAP / 2 - WIDTH, GAP / 2, 0.0),
        'health': ring_pieces(HALF, shared, 0.0, GAP / 2),
    }
    lines = [
        '<?xml version="1.0" encoding="UTF-8"?>',
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{FRAME}" height="{FRAME}" viewBox="0 0 {FRAME} {FRAME}">',
        f'  <rect id="background" x="0" y="0" width="{FRAME}" height="{FRAME}" fill="#000000"/>',
    ]
    for name, pieces in rings.items():
        lines += ring_group(name, pieces)
    lines.append('</svg>')
    with open(out, 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
