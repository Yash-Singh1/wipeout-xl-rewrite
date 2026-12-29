"""Placing scenery by the road: frames beside it, sweeps that follow it, and ground that keeps clear of it."""
import math

import numpy as np

from .mesh import Model, unit, V


def frame(road, place, side=0.0, up=0.0, s=None, upright=True):
    """(place, x axis, y axis, z axis) for Model.frame: at a place of the road, `side` right of its middle, z ahead."""
    at = road.s(place) if s is None else s
    line = road.line_at(at)
    if upright:
        x = unit(V(line.out[0], 0, line.out[2]))
        y = V(0, 1, 0)
    else:
        x, y = line.out, line.up
    return line.mid + x * side + y * up, x, y, np.cross(x, y)


def heading(road, place, s=None):
    """The way ahead at a place, degrees clockwise from +z."""
    line = road.line_at(road.s(place) if s is None else s)
    return math.degrees(math.atan2(-line.out[2], line.out[0]))


def steps(road, start, end, every):
    """Distances along the road from one place to another, about `every` apart."""
    a, b = road.s(start), road.s(end)
    if b <= a:
        b += road.length
    n = max(1, int(round((b - a) / every)))
    return [a + (b - a) * i / n for i in range(n + 1)]


class Clear:
    """Knows how near any point is to the road."""

    def __init__(self, road):
        self.road = road
        mids, half, s = [], [], []
        for sec in road.sections:
            for f in (0, .5):
                mids.append(sec.back.mid * (1 - f) + sec.front.mid * f)
                half.append(np.linalg.norm(sec.back.right - sec.back.left) / 2)
                s.append(sec.s)
        self.mids, self.half, self.s = np.array(mids), np.array(half), np.array(s)

    def edge(self, x, z, h=None, below=1e9, above=1e9):
        """The distance to the nearest road's edge (less than 0: over it), looking only at roads from `below` under h
        to `above` over it."""
        d = np.hypot(self.mids[:, 0] - x, self.mids[:, 2] - z) - self.half
        if h is not None:
            d = np.where((self.mids[:, 1] > h - below) & (self.mids[:, 1] < h + above), d, 1e9)
        return float(d.min())

    def height(self, x, z):
        """The height of the road nearest to a point, and how far its edge is."""
        d = np.hypot(self.mids[:, 0] - x, self.mids[:, 2] - z) - self.half
        i = int(d.argmin())
        return float(self.mids[i, 1]), float(d[i])

    def reach(self, s, side, start, most, margin=1500, h=None):
        """How far out from the road's middle at s one can go on a side before coming within `margin` of another part of
        the road (or of the same corner's other side)."""
        line = self.road.line_at(s)
        out = unit(V(line.out[0], 0, line.out[2])) * side
        apart = np.abs((self.s - s + self.road.length / 2) % self.road.length - self.road.length / 2) > 9000
        d = start
        while d < most:
            p = line.mid + out * (d + 700)
            near = np.hypot(self.mids[:, 0] - p[0], self.mids[:, 2] - p[2]) - self.half
            ok = near > np.where(apart, margin, (d + 700 - self.half) * .8)
            if h is not None:
                ok |= np.abs(self.mids[:, 1] - line.mid[1]) > h
            if not ok.all():
                break
            d += 700
        return d


def sweep(track, name, start, end, side, shape, texture, step=3560, tile=None, colour=1.0, most=30000, margin=2500, group=5, closed=False,
          both=False, light=True, upright=True, height_apart=None):
    """Something that follows the road on one side (-1 left, 1 right): walls of rock, pipes, ground. shape(s, k): its points across
    at distance s along the road, step k, [(out from the road's middle, height above it), ...], from the road outwards (what is
    seen is above and towards the road); points are held back where another part of the road is near. texture: one, or a list a strip
    each (None: no strip there); tile: (across, along) units a copy covers, or None: the whole strip and step. Cut into models of
    `group` steps."""
    road = track.road
    clear = Clear(road)
    at = steps(road, start, end, step)
    rows = []
    for k, s in enumerate(at):
        line = road.line_at(s)
        out = unit(V(line.out[0], 0, line.out[2])) * side if upright else line.out * side
        up = V(0, 1, 0) if upright else line.up
        pts = shape(s, k)
        limit = clear.reach(s, side, pts[0][0], most, margin, height_apart) if most else 1e9
        rows.append([line.mid + out * min(o, max(limit, pts[0][0])) + up * h for o, h in pts])
    made = []
    for g in range(0, len(at) - 1, group):
        m = track.model('%s%d' % (name, g // group), light=light)
        for k in range(g, min(g + group, len(at) - 1)):
            a, b = rows[k], rows[k + 1]
            for j in range(len(a) - 1):
                t = texture[j] if isinstance(texture, (list, tuple)) else texture
                if t is None:
                    continue
                quad = [b[j + 1], a[j + 1], a[j], b[j]] if side > 0 else [a[j + 1], b[j + 1], b[j], a[j]]
                if min(np.linalg.norm(quad[0] - quad[3]), np.linalg.norm(quad[1] - quad[2])) < 30 and \
                   max(np.linalg.norm(quad[0] - quad[3]), np.linalg.norm(quad[1] - quad[2])) < 60:
                    continue
                c = colour(s=at[k], j=j) if callable(colour) else colour
                if tile:
                    m.tiled(quad, t, np.linalg.norm(quad[0] - quad[1]), np.linalg.norm(quad[0] - quad[3]), tile, c, both=both)
                else:
                    m.face(quad, t, None, c, both=both)
        made.append(m)
    return made


def ground(track, name, height, texture, cell=8000, around=40000, tile=1, colour=1.0, group=4, keep=None, light=True, clear=None,
           under=900):
    """A floor of square cells over the whole plan and `around` beyond: height(x, z) its height, held `under` below any road over
    it; keep(x, z): which cells are made. tile: copies of the texture a cell."""
    road = track.road
    pts = np.array([s.centre for s in road.sections])
    x0, z0 = pts[:, 0].min() - around, pts[:, 2].min() - around
    nx, nz = int(math.ceil((pts[:, 0].max() + around - x0) / cell)), int(math.ceil((pts[:, 2].max() + around - z0) / cell))
    clear = clear or Clear(road)

    def h(i, j):
        x, z = x0 + i * cell, z0 + j * cell
        y = height(x, z)
        d = np.hypot(clear.mids[:, 0] - x, clear.mids[:, 2] - z) - clear.half
        near = d < cell * 1.1
        if near.any():
            y = min(y, clear.mids[near, 1].min() - under)
        return y
    grid = np.array([[h(i, j) for j in range(nz + 1)] for i in range(nx + 1)])
    made = []
    for gi in range(0, nx, group):
        for gj in range(0, nz, group):
            m = track.model('%s%d.%d' % (name, gi // group, gj // group), light=light)
            for i in range(gi, min(gi + group, nx)):
                for j in range(gj, min(gj + group, nz)):
                    x, z = x0 + i * cell, z0 + j * cell
                    if keep and not keep(x + cell / 2, z + cell / 2):
                        continue
                    quad = [V(x, grid[i, j + 1], z + cell), V(x + cell, grid[i + 1, j + 1], z + cell), V(x + cell, grid[i + 1, j], z), V(x, grid[i, j], z)]
                    t = texture(x + cell / 2, z + cell / 2) if callable(texture) else texture
                    m.tiled(quad, t, cell, cell, cell / tile, colour)
            made.append(m)
    return made
