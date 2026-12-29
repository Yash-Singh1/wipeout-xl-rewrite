"""Skies: a panorama painted all round and cut into pictures, on a cylinder about the camera, with a cap above and a floor
below that go on in the panorama's edge colours."""
import math

import numpy as np

from .mesh import Model
from .paint import Texture, kmeans, quantize, rgb

RADIUS = 19000


def panorama(track, paint, low=-8.0, high=42.0, columns=16, rows=4, zenith=None, below=None, size=64):
    """paint(azimuth, elevation, x, y) gives the picture: arrays of degrees (azimuth clockwise from the way +z points),
    and of 0-1 across and down the whole, to (h, w, 3). zenith, below: colours the cap and the floor go to."""
    w, h = columns * size, rows * size
    y, x = np.mgrid[0:h, 0:w]
    u, v = (x + .5) / w, (y + .5) / h
    # (heights on the cylinder are even in the tangent, not the angle)
    t0, t1 = math.tan(math.radians(high)), math.tan(math.radians(low))
    tall = t0 + (t1 - t0) * v
    picture = np.clip(paint(u * 360, np.degrees(np.arctan(tall)), u, v), 0, 1)
    m = Model('sky')
    edge = lambda c, row: [((RADIUS * math.sin(2 * math.pi * c / columns)), RADIUS * (t0 + (t1 - t0) * row / rows),
                            RADIUS * math.cos(2 * math.pi * c / columns)) for _ in (0,)][0]
    for r in range(rows):
        for c in range(columns):
            piece = picture[r * size:(r + 1) * size, c * size:(c + 1) * size]
            around = np.take(picture[max(0, r * size - 4):(r + 1) * size + 4], range(c * size - 4, (c + 1) * size + 4), axis=1, mode='wrap')
            if np.ptp(piece, axis=(0, 1)).max() < .012:
                m.face([edge(c, r), edge(c + 1, r), edge(c + 1, r + 1), edge(c, r + 1)], None, None, piece.mean((0, 1)), lit=False)
                continue
            t = track.sky_texture('sky%d.%d' % (r, c), piece, palette=kmeans(around, 16), dither=.8)
            m.face([edge(c, r), edge(c + 1, r), edge(c + 1, r + 1), edge(c, r + 1)], t, None, 1.0, lit=False)
    rim = [picture[0, c * size:(c + 1) * size].mean(0) for c in range(columns)]
    foot = [picture[-1, c * size:(c + 1) * size].mean(0) for c in range(columns)]
    top = np.mean(rim, 0) if zenith is None else rgb(zenith)
    floor = np.mean(foot, 0) if below is None else rgb(below)
    corner = lambda row, c: (row[(c - 1) % columns] + row[c % columns]) / 2
    peak, deep = RADIUS * max(t0 * 1.25, t0 + .25), RADIUS * min(t1 * 2, t1 - .35)
    for c in range(columns):
        ring = lambda k, f, hh: (RADIUS * f * math.sin(2 * math.pi * k / columns), hh, RADIUS * f * math.cos(2 * math.pi * k / columns))
        a, b = corner(rim, c), corner(rim, c + 1)
        half = lambda q: q * .45 + top * .55
        y1 = RADIUS * t0 * .4 + peak * .6
        m.face([ring(c, .62, y1), ring(c + 1, .62, y1), edge(c + 1, 0), edge(c, 0)], None, None, [half(a), half(b), b, a], lit=False)
        m.face([(0, peak, 0), ring(c + 1, .62, y1), ring(c, .62, y1)], None, None, np.array([top, half(b), half(a)]), lit=False)
        a, b = corner(foot, c), corner(foot, c + 1)
        m.face([edge(c, rows), edge(c + 1, rows), (0, deep, 0)], None, None, np.array([a, b, floor]), lit=False)
    m.pivot = (0, 0, 0)
    track.sky = [m]
    return picture


def gradient(elevation, stops):
    """Colours by elevation: stops [(degrees, colour), ...] from low to high."""
    at = [s[0] for s in stops]
    c = np.array([rgb(s[1]) if isinstance(s[1], str) else s[1] for s in stops])
    return np.stack([np.interp(elevation, at, c[:, k]) for k in range(3)], -1)


def disc(azimuth, elevation, at, radius):
    """How far each point is from a point of the sky, 0 there and 1 at radius (degrees)."""
    da = (azimuth - at[0] + 180) % 360 - 180
    return np.hypot(da * np.cos(np.radians(elevation)), elevation - at[1]) / radius
