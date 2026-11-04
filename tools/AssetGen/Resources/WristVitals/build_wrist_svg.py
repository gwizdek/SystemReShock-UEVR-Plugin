"""Builds the wrist vitals rings as an SVG of hexagons (wrist_vitals.svg), for editing in Figma.

The SVG is 256 x 256 units, one unit per texture pixel, with a group per ring (health, energy).
In a ring, segment p is the 6-point path <ring>-seg<pp>: p = 0 is the tag at the top-right with
the icon, then counter-clockwise on screen: 5 chevrons on the top, the top-left corner piece,
5 on the left, the bottom-left corner, 5 on the bottom, the bottom-right corner, 5 on the right.
<ring>-icon is cut out of the tag. The shapes are final: the space between them is the gap.

Each piece is built as a cell that touches its neighbours; its shared edges are then moved in
by half a gap and its points are where the moved edges meet.
"""
import os
import sys

import numpy as np

FRAME = 256
GAP = 3.4

# half: centreline half size; width: band width; chamfer: cut of a corner piece's outer corner;
# tag_tip: distance of the tag's tip from the top-right centreline corner; tag_point: depth of
# the tag's pointed back end. A corner piece is a chevron bent round the corner: its notch tip
# is at the centreline corner, its front tip one band width into the next side.
RINGS = {
    'energy': dict(half=70.0, width=29.0, chamfer=10.0, tag_tip=25.0, tag_point=5.5,
                   icon='bolt', colour='#0050c8'),
    'health': dict(half=106.0, width=29.0, chamfer=10.0, tag_tip=42.0, tag_point=5.5,
                   icon='plus', colour='#00e664'),
}

# Sides in travel order: start corner (in units of h), travel direction, outward normal.
SIDES = [
    ((1, -1), (-1, 0), (0, -1)),    # top, from the top-right corner
    ((-1, -1), (0, 1), (-1, 0)),    # left
    ((-1, 1), (1, 0), (0, 1)),      # bottom
    ((1, 1), (0, -1), (1, 0)),      # right
]
PLUS = [(-3, -9), (3, -9), (3, -3), (9, -3), (9, 3), (3, 3), (3, 9), (-3, 9), (-3, 3), (-9, 3), (-9, -3), (-3, -3)]
BOLT = [(3.0, -8.5), (-5.5, 1.8), (-0.8, 1.8), (-3.0, 8.5), (5.5, -1.8), (0.8, -1.8)]


class Ring:
    def __init__(self, ring):
        self.c = FRAME / 2
        self.h = ring['half']
        self.hw = ring['width'] / 2
        self.r = ring

    def side_point(self, s, t, off):
        """Point at distance t along side s from its start corner, off outwards of the centreline."""
        (cx, cy), (tx, ty), (nx, ny) = SIDES[s]
        return np.array([self.c + cx * self.h + t * tx + off * nx, self.c + cy * self.h + t * ty + off * ny])

    def corner_point(self, s, x, y):
        """Corner at the end of side s. x points back along side s, y along side s + 1."""
        (cx, cy), (bx, by), _ = SIDES[(s + 1) % 4]
        _, (ax, ay), _ = SIDES[s]
        return np.array([self.c + cx * self.h - x * ax + y * bx, self.c + cy * self.h - x * ay + y * by])

    def v_edge(self, s, u):
        """Forward-pointing V across side s with its tip at t = u: outer, tip, inner."""
        hw = self.hw
        return [self.side_point(s, u - hw, hw), self.side_point(s, u, 0), self.side_point(s, u - hw, -hw)]

    def incoming(self, s):
        """Front edge of side s's last chevron: tip at the corner, inner arm to the inner corner."""
        return self.v_edge(s, 2 * self.h)

    def outgoing(self, s):
        """Front edge of the corner piece after side s: inner arm from the inner corner."""
        return self.v_edge((s + 1) % 4, 2 * self.hw)

    def lead_tip(self):
        return 2 * self.h - self.hw - GAP

    def side_edges(self, s):
        """Back edge of each of the side's 5 chevrons, then the front edge of the last one."""
        h = self.h
        if s == 0:
            first, end = self.r['tag_tip'], 2 * h
            back = self.v_edge(0, first)
        else:
            first = 2 * self.hw
            end = self.lead_tip() if s == 3 else 2 * h
            back = self.outgoing(s - 1)
        step = (end - first) / 5
        front = self.v_edge(3, end) if s == 3 else self.incoming(s)
        return [back] + [self.v_edge(s, first + k * step) for k in range(1, 5)] + [front]


def chevron(back, front, front_shared):
    g = GAP / 2
    gf = g if front_shared else 0.0
    return [back[0], back[1], back[2], front[2], front[1], front[0]], [g, g, 0.0, gf, gf, 0.0]


def corner_piece(ring, s):
    """Chevron bent round the corner: the notch, the band's inner corner, the front tip and the
    cut outer corner."""
    inc, out = ring.incoming(s), ring.outgoing(s)
    hw, ch = ring.hw, ring.r['chamfer']
    cut = [ring.corner_point(s, -hw, ch - hw), ring.corner_point(s, ch - hw, -hw)]
    g = GAP / 2
    return [inc[0], inc[1], inc[2], out[1], out[0]] + cut, [g, g, g, g, 0.0, 0.0, 0.0]


def tag(ring, front):
    hw, d = ring.hw, ring.r['tag_point']
    top, point, bottom = ring.side_point(0, -hw + d, hw), ring.side_point(0, -hw, 0), ring.side_point(0, -hw + d, -hw)
    g = GAP / 2
    return [top, front[0], front[1], front[2], bottom, point], [0.0, g, g, 0.0, 0.0, 0.0]


def inset(points, offsets):
    """Moves edge i (from point i to i + 1) inwards by offsets[i] and returns where the moved
    edges meet."""
    pts = np.array(points, np.float64)
    area = np.sum(pts[:, 0] * np.roll(pts[:, 1], -1) - np.roll(pts[:, 0], -1) * pts[:, 1])
    lines = []
    for i, off in enumerate(offsets):
        d = pts[(i + 1) % len(pts)] - pts[i]
        d /= np.linalg.norm(d)
        normal = np.array([-d[1], d[0]]) * np.sign(area)
        lines.append((pts[i] + normal * off, d))
    result = []
    for i in range(len(lines)):
        (p1, d1), (p2, d2) = lines[i - 1], lines[i]
        s = np.linalg.solve(np.column_stack([d1, -d2]), p2 - p1)[0]
        result.append(p1 + d1 * s)
    return result


def ring_pieces(ring):
    pieces = []
    for s in range(4):
        edges = ring.side_edges(s)
        pieces.append(tag(ring, edges[0]) if s == 0 else corner_piece(ring, s - 1))
        for k in range(5):
            pieces.append(chevron(edges[k], edges[k + 1], front_shared=not (s == 3 and k == 4)))
    return [inset(points, offsets) for points, offsets in pieces]


def path_d(poly):
    return 'M ' + ' L '.join(f'{x:.3f} {y:.3f}' for x, y in poly) + ' Z'


def ring_group(name, ring_def):
    ring = Ring(ring_def)
    lines = [f'  <g id="{name}">']
    for p, poly in enumerate(ring_pieces(ring)):
        lines.append(f'    <path id="{name}-seg{p:02d}" fill="{ring_def["colour"]}" d="{path_d(poly)}"/>')
    icon = PLUS if ring_def['icon'] == 'plus' else BOLT
    centre = ring.side_point(0, 0, 0)
    lines.append(f'    <path id="{name}-icon" fill="#000000" d="{path_d(np.array(icon) + centre)}"/>')
    lines.append('  </g>')
    return lines


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), 'wrist_vitals.svg')
    lines = [
        '<?xml version="1.0" encoding="UTF-8"?>',
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{FRAME}" height="{FRAME}" viewBox="0 0 {FRAME} {FRAME}">',
        f'  <rect id="background" x="0" y="0" width="{FRAME}" height="{FRAME}" fill="#000000"/>',
    ]
    for name, ring_def in RINGS.items():
        lines += ring_group(name, ring_def)
    lines.append('</svg>')
    with open(out, 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
