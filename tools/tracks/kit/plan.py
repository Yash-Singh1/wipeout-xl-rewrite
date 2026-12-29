"""A picture of a road's plan, to judge its shape by: from above, coloured by height, with its places, pads, jumps, gates
and scenery, and along its foot how its height, turning and width go round the lap."""
import colorsys
import math

import numpy as np
from PIL import Image, ImageDraw

from . import layout


def draw(track, path, size=1100):
    road = track.road if hasattr(track, 'road') else track
    S = road.sections
    pts = np.array([[*s.back.left[[0, 2]], *s.back.right[[0, 2]], *s.front.right[[0, 2]], *s.front.left[[0, 2]]] for s in S])
    xs, zs = pts[:, 0::2], pts[:, 1::2]
    lo, hi = np.array([xs.min(), zs.min()]) - 9000, np.array([xs.max(), zs.max()]) + 9000
    k = size / max(hi - lo)
    h = int((hi - lo)[1] * k)
    im = Image.new('RGB', (size, h + 330), (18, 20, 26))
    d = ImageDraw.Draw(im)
    at = lambda x, z: ((x - lo[0]) * k, h - (z - lo[1]) * k)
    for m in getattr(track, 'models', []):
        if m.polygons:
            p = np.array([q for poly in m.polygons for q in poly.points])
            if np.ptp(p[:, 0]) < 60000:
                a, b = at(p[:, 0].min(), p[:, 2].max()), at(p[:, 0].max(), p[:, 2].min())
                d.rectangle([a, b], outline=(60, 66, 80))
    heights = np.array([s.centre[1] for s in S])
    order = np.argsort(heights)
    for i in order:
        s, f = S[i], (heights[i] - heights.min()) / max(1, np.ptp(heights))
        c = tuple(int(v * 255) for v in colorsys.hsv_to_rgb(.62 - .62 * f, .75, .95))
        if s.flags & layout.JUMP:
            c = (255, 255, 255)
        d.polygon([at(*p) for p in pts[i].reshape(4, 2)], fill=c, outline=(20, 22, 28))
        for side, mark in enumerate(s.marks):
            m = s.centre + (s.front.out * (900 if side else -900))
            if mark & layout.SPEED_UP:
                x, y = at(m[0], m[2])
                d.ellipse([x - 4, y - 4, x + 4, y + 4], fill=(40, 90, 255), outline=(255, 255, 255))
            if mark & (layout.WEAPON_LEFT | layout.WEAPON_RIGHT):
                x, y = at(m[0], m[2])
                d.ellipse([x - 4, y - 4, x + 4, y + 4], fill=(40, 220, 90), outline=(0, 0, 0))
    s = S[road.start]
    d.line([at(*s.front.left[[0, 2]]), at(*s.front.right[[0, 2]])], fill=(255, 255, 0), width=5)
    for i in range(len(road.corners)):
        p = road.point(road.s(float(i)), 4200)
        x, y = at(p[0], p[2])
        d.text((x - 5, y - 6), str(i), fill=(255, 255, 255))
    a = S[road.start + 8].centre
    b = S[road.start + 11].centre
    d.line([at(a[0], a[2]), at(b[0], b[2])], fill=(255, 255, 0), width=3)
    # along the lap
    n = road.main
    base = h + 10
    x = lambda i: 30 + (size - 60) * i / n
    d.line([(x(i), base + 90 - 80 * (heights[i] - heights.min()) / max(1, np.ptp(heights))) for i in range(n)], fill=(255, 190, 60), width=2)
    head = [math.atan2(s.heading[0], s.heading[2]) for s in S[:n]]
    turn = [((math.degrees(head[(i + 1) % n] - head[i]) + 180) % 360) - 180 for i in range(n)]
    for i, t in enumerate(turn):
        d.line([(x(i), base + 160), (x(i), base + 160 - max(-45, min(45, t)) * 1.3)], fill=(90, 200, 255) if t > 0 else (255, 110, 110), width=2)
    width = [np.linalg.norm(s.back.right - s.back.left) for s in S[:n]]
    d.line([(x(i), base + 290 - (width[i] - 2000) / 40) for i in range(n)], fill=(150, 255, 150), width=2)
    for i in range(len(road.corners)):
        q = road.index(float(i))
        d.line([(x(q), base), (x(q), base + 300)], fill=(60, 60, 70))
        d.text((x(q) + 2, base + 300), str(i), fill=(200, 200, 200))
    d.text((2, base + 40), 'h', fill=(255, 190, 60))
    d.text((2, base + 154), 'turn', fill=(90, 200, 255))
    d.text((2, base + 262), 'wide', fill=(150, 255, 150))
    im.save(path)
    return path


def sheet(track, path, width=1320):
    """All of a track's pictures as they are in the game, with their names: the road's tiles first."""
    from .paint import Texture
    items = [(t.name, Image.fromarray((t.picture * 255).astype(np.uint8))) for t in track.tiles]
    items += [(t.name, t.show()) for t in list(track.textures) + list(track.sky_textures)]
    x = y = row = 0
    places = []
    for name, im in items:
        if x + im.width + 4 > width:
            x, y, row = 0, y + row + 16, 0
        places.append((x, y, name, im))
        x += im.width + 4
        row = max(row, im.height)
    out = Image.new('RGB', (width, y + row + 16), (40, 40, 46))
    d = ImageDraw.Draw(out)
    for x, y, name, im in places:
        out.paste(im, (x, y))
        d.text((x, y + im.height + 1), name[:max(3, im.width // 6)], fill=(230, 230, 230))
    out.save(path)
    return path
