"""Scenery: models made of polygons in the world's own places, written as XL's scene models (.prm).

Points are (x, h, z), h up. A polygon's corners go clockwise as seen from its front; it is seen from its front only
unless it is made with both=True. Colours are 0-1 (and up to 2: twice as bright as the texture), a corner each or one for all;
Light works out what the sun, the sky and lamps give.
"""
import math
import struct

import numpy as np

V = lambda *a: np.array(a, float)


def unit(v):
    n = np.linalg.norm(v)
    return v / n if n else v


class Light:
    """The light baked into the scenery and the road: a sun, the sky above and the ground below, and lamps."""

    def __init__(self, sun=(0.5, 0.7, 0.3), sun_colour=(1, 1, 1), sky=(.45, .45, .5), ground=(.25, .25, .25), strength=1.0):
        self.sun, self.sun_colour = unit(V(*sun)), V(*sun_colour) * strength
        self.sky, self.ground = V(*sky), V(*ground)
        self.lamps = []         # (place, colour, reach)
        self.shade = []         # functions (point) -> 0-1 of the sun let through
        self.fog = None         # (h0, h1, colour): the colour it all goes to at h0, none at h1

    def lamp(self, at, colour, reach):
        self.lamps.append((np.array(at, float), V(*colour), reach))
        self._lamps = None

    def at(self, p, n=None):
        """The light on a point with a normal (None: on something seen from all sides)."""
        p = np.asarray(p, float)
        up = 0.5 if n is None else (n[1] + 1) / 2
        c = self.sky * up + self.ground * (1 - up)
        sun = 0.5 if n is None else max(0.0, float(np.dot(n, self.sun)))
        for f in self.shade:
            sun *= f(p)
        c = c + self.sun_colour * sun
        if self.lamps:
            if getattr(self, '_lamps', None) is None:
                self._lamps = (np.array([l[0] for l in self.lamps]), np.array([l[1] for l in self.lamps]),
                               np.array([l[2] for l in self.lamps], float))
            at, colour, reach = self._lamps
            d = at - p
            far = np.linalg.norm(d, axis=1)
            near = np.nonzero(far < reach)[0]
            if len(near):
                f = (1 - far[near] / reach[near]) ** 2
                if n is not None:
                    f = f * np.clip(d[near] @ n / np.maximum(far[near], 1) * 0.7 + 0.45, 0, 1)
                c = c + (colour[near] * f[:, None]).sum(0)
        if self.fog:
            h0, h1, colour = self.fog
            f = np.clip((p[1] - h0) / (h1 - h0), 0, 1)
            c = c * f + V(*colour) * (1 - f)
        return c


class Polygon:
    __slots__ = ('points', 'texture', 'uv', 'colours', 'both', 'glow')

    def __init__(self, points, texture, uv, colours, both, glow):
        self.points, self.texture, self.uv, self.colours, self.both, self.glow = points, texture, uv, colours, both, glow


class Model:
    """A model: polygons (up to four corners), and where its middle is. `pivot` is the point it turns about (a moving
    model's; the middle of its corners when left out)."""

    def __init__(self, name, light=None, pivot=None):
        self.name, self.light, self.pivot = name[:15], light, pivot
        self.polygons = []
        self.matrix = np.eye(3)
        self.place = V(0, 0, 0)

    # ---- where what is added next goes ----

    def move(self, at=(0, 0, 0), heading=0.0, scale=1.0, pitch=0.0, roll=0.0):
        """Whatever is added next is given in a space of its own: turned (degrees, heading clockwise from above, x to the
        right, z ahead), scaled, and put at a point of the world."""
        h, p, r = math.radians(heading), math.radians(pitch), math.radians(roll)
        yaw = np.array([[math.cos(h), 0, math.sin(h)], [0, 1, 0], [-math.sin(h), 0, math.cos(h)]])
        tip = np.array([[1, 0, 0], [0, math.cos(p), math.sin(p)], [0, -math.sin(p), math.cos(p)]])
        lean = np.array([[math.cos(r), math.sin(r), 0], [-math.sin(r), math.cos(r), 0], [0, 0, 1]])
        s = np.diag(np.broadcast_to(np.asarray(scale, float), 3))
        self.matrix, self.place = yaw @ tip @ lean @ s, np.array(at, float)
        return self

    def frame(self, at, x, y, z):
        """... with its axes given: x to the right, y up, z ahead."""
        self.matrix, self.place = np.stack([unit(np.asarray(a, float)) for a in (x, y, z)], 1), np.array(at, float)
        return self

    def to(self, p):
        return self.matrix @ np.asarray(p, float) + self.place

    # ---- polygons ----

    def face(self, points, texture=None, uv=None, colour=1.0, both=False, glow=False, lit=True, split=0):
        """A polygon of three or four corners. uv: a corner each, 0-1 across the texture (v down it), all of it when left
        out. colour: one or a corner each. lit: the model's light is multiplied in. glow: added to what is
        behind it (its texture is made with glow). split: cut into squares no longer than this."""
        points = [self.to(p) for p in points]
        n = len(points)
        if uv is None:
            uv = [(0, 0), (1, 0), (1, 1), (0, 1)][:n]
        colour = np.asarray(colour, float)
        colours = np.array([np.broadcast_to(c, 3) for c in colour]) if colour.ndim == 2 or (
            colour.ndim == 1 and len(colour) == n and n != 3) else np.tile(np.broadcast_to(colour, 3), (n, 1))
        if split and n == 4:
            a, b, c, d = points
            across = max(1, int(math.ceil(max(np.linalg.norm(b - a), np.linalg.norm(c - d)) / split)))
            down = max(1, int(math.ceil(max(np.linalg.norm(d - a), np.linalg.norm(c - b)) / split)))
            if across * down > 1:
                def mix(q, u, v):
                    q = [np.asarray(x, float) for x in q]
                    return (q[0] * (1 - u) + q[1] * u) * (1 - v) + (q[3] * (1 - u) + q[2] * u) * v
                for j in range(down):
                    for i in range(across):
                        at = [(i / across, j / down), ((i + 1) / across, j / down), ((i + 1) / across, (j + 1) / down),
                              (i / across, (j + 1) / down)]
                        self._add([mix(points, *t) for t in at], texture, [tuple(mix(uv, *t)) for t in at],
                                  np.array([mix(colours, *t) for t in at]), both, glow, lit)
                return self
        self._add(points, texture, uv, colours, both, glow, lit)
        return self

    def _add(self, points, texture, uv, colours, both, glow, lit):
        if lit and self.light:
            normal = unit(np.cross(points[1] - points[0], points[2] - points[0]))
            if not normal.any() and len(points) == 4:
                normal = unit(np.cross(points[2] - points[0], points[3] - points[0]))
            colours = colours * np.array([self.light.at(p, normal) for p in points])
        self.polygons.append(Polygon([np.array(p) for p in points], texture, uv, np.array(colours), both, glow))

    def box(self, x0, x1, y0, y1, z0, z1, texture=None, tile=None, top=None, sides='lrfbtu', colour=1.0, taper=1.0, split=0,
            lit=True, taper_z=None):
        """A box. tile: units a copy of the texture covers (each side is cut where the copies meet); None: each side has
        the whole texture. top: another texture for its top. sides: which (left, right, front (towards +z), back, top,
        under). taper: how wide its top is beside its foot."""
        cx, cz = (x0 + x1) / 2, (z0 + z1) / 2
        tz = taper if taper_z is None else taper_z
        t = lambda x, z: (cx + (x - cx) * taper, y1, cz + (z - cz) * tz)
        f = lambda x, z: (x, y0, z)
        w, h, d = abs(x1 - x0), abs(y1 - y0), abs(z1 - z0)
        quads = {'b': ([t(x0, z0), t(x1, z0), f(x1, z0), f(x0, z0)], w, h),
                 'f': ([t(x1, z1), t(x0, z1), f(x0, z1), f(x1, z1)], w, h),
                 'l': ([t(x0, z1), t(x0, z0), f(x0, z0), f(x0, z1)], d, h),
                 'r': ([t(x1, z0), t(x1, z1), f(x1, z1), f(x1, z0)], d, h),
                 't': ([t(x0, z1), t(x1, z1), t(x1, z0), t(x0, z0)], w, d),
                 'u': ([f(x0, z0), f(x1, z0), f(x1, z1), f(x0, z1)], w, d)}
        for s in sides:
            quad, across, down = quads[s]
            self.tiled(quad, (top or texture) if s in 'tu' else texture, across, down, tile, colour, split, lit)
        return self

    def tiled(self, quad, texture, across, down, tile=None, colour=1.0, split=0, lit=True, both=False, glow=False,
              shift=(0, 0)):
        """A four-cornered face with copies of a texture, each `tile` units (or (across, down)) large."""
        if not tile:
            return self.face(quad, texture, None, colour, lit=lit, split=split, both=both, glow=glow)
        tw, th = tile if isinstance(tile, (tuple, list)) else (tile, tile)
        nx, ny = max(1, int(round(across / tw))), max(1, int(round(down / th)))
        a, b, c, d = [np.asarray(p, float) for p in quad]
        col = np.asarray(colour, float)
        corner = [np.broadcast_to(k, 3) for k in col] if col.ndim == 2 else None

        def mix(q, u, v):
            return (q[0] * (1 - u) + q[1] * u) * (1 - v) + (q[3] * (1 - u) + q[2] * u) * v
        for j in range(ny):
            for i in range(nx):
                at = [(i / nx, j / ny), ((i + 1) / nx, j / ny), ((i + 1) / nx, (j + 1) / ny), (i / nx, (j + 1) / ny)]
                self.face([mix((a, b, c, d), *t) for t in at], texture, None,
                          [mix(corner, *t) for t in at] if corner else colour, lit=lit, split=split, both=both, glow=glow)
        return self

    def tube(self, points, radius, sides=8, texture=None, tile=None, colour=1.0, lit=True, inside=False, ends=False,
             around=1, start=0.0, sweep=360.0, up=(0, 1, 0), both=False, uv_along=None):
        """A pipe along points (radius: one or a point each). around: copies of the texture round it; tile: units a
        copy covers along it. sweep: part of the circle, from start (0: up, clockwise looking ahead). inside: seen
        from within."""
        points = [np.asarray(p, float) for p in points]
        radius = list(np.broadcast_to(radius, len(points)))
        rings, along = [], [0.0]
        up = np.asarray(up, float)
        for i, p in enumerate(points):
            ahead = unit(points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)])
            side = np.cross(up, ahead)
            if np.linalg.norm(side) < 1e-3:
                side = np.cross(V(0, 0, 1) if abs(ahead[1]) > .9 else V(1, 0, 0), ahead)
            side = unit(side)
            top = unit(np.cross(ahead, side))
            ring = []
            for k in range(sides + 1):
                t = math.radians(start + sweep * k / sides)
                ring.append(p + (side * math.sin(t) + top * math.cos(t)) * radius[i])
            rings.append(ring)
            if i:
                along.append(along[-1] + np.linalg.norm(p - points[i - 1]))
        for i in range(len(points) - 1):
            v0, v1 = (0, 1) if not tile else (along[i] / tile, along[i + 1] / tile)
            if tile:
                v1 = v0 - math.floor(v0) + max(0.02, v1 - v0)
                v0 -= math.floor(v0)
                if v1 > 1:
                    v0, v1 = (0, 1) if v1 - v0 >= .98 else (1 - (v1 - v0), 1)
            for k in range(sides):
                u0, u1 = around * k / sides % 1, 0
                u1 = u0 + around / sides
                if u1 > 1.001:
                    u0, u1 = 0, min(1, around / sides)
                a, b, c, d = rings[i + 1][k], rings[i + 1][k + 1], rings[i][k + 1], rings[i][k]
                uv = [(u0, 1 - v1), (u1, 1 - v1), (u1, 1 - v0), (u0, 1 - v0)]
                c4 = colour[i:i + 2] if isinstance(colour, list) else None
                cc = [c4[1], c4[1], c4[0], c4[0]] if c4 else colour
                if c4:
                    cc = [np.broadcast_to(x, 3) for x in cc]
                if not radius[i]:
                    tri, tuv = [a, b, c], uv[:3]
                    cc = cc[:3] if c4 else cc
                elif not radius[i + 1]:
                    tri, tuv = [a, c, d], [uv[0], uv[2], uv[3]]
                    cc = [cc[0], cc[2], cc[3]] if c4 else cc
                else:
                    tri, tuv = [a, b, c, d], uv
                if inside:
                    tri, tuv = tri[::-1], tuv[::-1]
                    cc = cc[::-1] if c4 else cc
                self.face(tri, texture, tuv, cc, lit=lit, both=both)
        if ends:
            # The ring runs clockwise looking along the tube. Its fan
            # already faces the viewer at the first end. Map one disc
            # across the cap so the texture also meets at shared edges.
            angles = np.radians(np.linspace(start, start + sweep, sides + 1))
            rim = list(zip(.5 + .5 * np.sin(angles), .5 - .5 * np.cos(angles)))
            for end in (0, -1):
                if not radius[end]:
                    continue
                ring = rings[end]
                col = colour[end] if isinstance(colour, list) else colour
                reverse = (end == -1) != inside
                for k in range(sides):
                    a, b = (k + 1, k) if reverse else (k, k + 1)
                    self.face([points[end], ring[a], ring[b]], texture, [(.5, .5), rim[a], rim[b]],
                              col, lit=lit, both=both)
        return self

    def lathe(self, profile, sides=12, texture=None, colour=1.0, lit=True, around=1, start=0.0, sweep=360.0, tiles=None,
              both=False):
        """A shape turned about the vertical axis: profile (radius, height) from its foot up."""
        n = len(profile)
        for i in range(n - 1):
            (r0, y0), (r1, y1) = profile[i], profile[i + 1]
            tex = texture[i] if isinstance(texture, list) else texture
            col = colour[i] if isinstance(colour, list) else colour
            for k in range(sides):
                t0, t1 = (math.radians(start + sweep * j / sides) for j in (k, k + 1))
                u0 = (around * k / sides) % 1
                u1 = min(1.0, u0 + around / sides)
                p = lambda r, y, t: (r * math.sin(t), y, r * math.cos(t))
                quad = [p(r1, y1, t1), p(r1, y1, t0), p(r0, y0, t0), p(r0, y0, t1)]
                uv = [(u0, 0), (u1, 0), (u1, 1), (u0, 1)]
                if r1 == 0:
                    quad, uv = [quad[0], quad[2], quad[3]], [uv[0], uv[2], uv[3]]
                elif r0 == 0:
                    quad, uv = quad[:3], uv[:3]
                self.face(quad, tex, uv, col, lit=lit, both=both)
        return self

    def copy(self, name=None):
        m = Model(name or self.name, self.light, self.pivot)
        m.polygons = list(self.polygons)
        return m


def strut(model, a, b, size, texture=None, colour=1.0, tile=None, lit=True):
    """A square beam from one point to another (in the model's space)."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    ahead = unit(b - a)
    side = np.cross(V(0, 1, 0), ahead)
    side = unit(side) if np.linalg.norm(side) > 1e-3 else V(1, 0, 0)
    up = np.cross(ahead, side)
    w, h = (size if isinstance(size, (tuple, list)) else (size, size))
    s, u = side * w / 2, up * h / 2
    length = np.linalg.norm(b - a)
    for p, q in ((-s + u, s + u), (s + u, s - u), (s - u, -s - u), (-s - u, -s + u)):
        quad = [b + p, b + q, a + q, a + p]
        n = max(1, int(round(length / tile))) if tile else 1
        for i in range(n):
            f0, f1 = i / n, (i + 1) / n
            model.face([quad[3] + (quad[0] - quad[3]) * f1, quad[2] + (quad[1] - quad[2]) * f1,
                        quad[2] + (quad[1] - quad[2]) * f0, quad[3] + (quad[0] - quad[3]) * f0], texture, None, colour, lit=lit)
    return model


def write(models, textures):
    """The .prm of models: their polygons gouraud shaded (flat where the corners are alike)."""
    out = bytearray()
    report = []
    for m in models:
        if not m.polygons:
            continue
        allp = np.array([p for poly in m.polygons for p in poly.points])
        middle = np.round((allp.min(0) + allp.max(0)) / 2) if m.pivot is None else np.round(np.asarray(m.pivot, float))
        index, verts, prims = {}, [], bytearray()

        def vertex(p):
            q = tuple(int(round(v)) for v in (p[0] - middle[0], -(p[1] - middle[1]), p[2] - middle[2]))
            if max(abs(v) for v in q) > 32000:
                raise ValueError('%s: too large (%s)' % (m.name, q))
            if q not in index:
                index[q] = len(verts)
                verts.append(q)
            return index[q]

        for poly in m.polygons:
            n = len(poly.points)
            order = (0, 1, 3, 2) if n == 4 else (0, 1, 2)
            corners = [vertex(poly.points[k]) for k in order]
            rgb = [tuple(int(v) for v in np.clip(np.round(poly.colours[k] * (128 if poly.texture else 255)), 0, 255)) for k in order]
            flag = (0 if poly.both else 1) | (4 if poly.glow else 0)
            flat = max(max(abs(a - b) for a, b in zip(c, rgb[0])) for c in rgb) < 3
            if poly.texture:
                number = textures.index(poly.texture)
                t = poly.texture
                uv = []
                for k in order:
                    u, v = poly.uv[k]
                    uv += [int(np.clip(round(u * (t.w - 1)), 0, 255)), int(np.clip(round(v * (t.h - 1)), 0, 255))]
                if flat:
                    kind = 4 if n == 4 else 2
                    prims += struct.pack('>hh%dhhhh' % n, kind, flag, *corners, number, 0, 0) + bytes(uv) + bytes(2)
                    prims += bytes(rgb[0]) + b'\0'
                else:
                    kind = 8 if n == 4 else 6
                    prims += struct.pack('>hh%dhhhh' % n, kind, flag, *corners, number, 0, 0) + bytes(uv) + bytes(2)
                    prims += b''.join(bytes(c) + b'\0' for c in rgb)
            else:
                kind = (3 if n == 4 else 1) + (0 if flat else 4)
                prims += struct.pack('>hh%dh' % n, kind, flag, *corners) + (b'\0\0' if n == 3 else b'')
                prims += b''.join(bytes(c) + b'\0' for c in (rgb[:1] if flat else rgb))
        extent = int(math.ceil(max(math.sqrt(v[0] ** 2 + v[1] ** 2 + v[2] ** 2) for v in verts)))
        if len(verts) > 1000:
            raise ValueError('%s: %d corners (a model has at most 1000)' % (m.name, len(verts)))
        head = m.name.encode('ascii')[:15].ljust(16, b'\0')
        head += struct.pack('>hhihhihhi', len(verts), 0, 0, 0, 0, 0, len(m.polygons), 0, 0)
        head = head.ljust(52, b'\0') + struct.pack('>ihh', extent, 0, 0) + bytes(4)
        skeleton = struct.pack('>9h2x3i', 4096, 0, 0, 0, 4096, 0, 0, 0, 4096, int(middle[0]), -int(middle[1]), int(middle[2]))
        out += head + skeleton.ljust(80, b'\0')
        for v in verts:
            out += struct.pack('>4h', *v, 0)
        out += prims
        m.middle, m.extent = middle, extent
        report.append((m.name, len(verts), len(m.polygons), extent))
    return bytes(out), report
