"""STARBASE ZERO: a rocket company's floating prototype: steel platforms held over the sea by engines, at sunrise.

The lap: a fast start along the assembly bay, a gap between two platforms, through a booster lying on its side, then hard
on the airbrakes down among the tanks; round and up the launch tower, a turn and a half about the rocket that stands in
it; and off the end of its top arm, down to the landing ship, to slide round the booster that has just come back."""
import math

import numpy as np

from kit import *
from kit import place, roads, sky
from kit.paint import *

K = 1000
ORANGE, STEEL, BLACK, WHITE = '#e8641e', '#9aa0ac', '#15161b', '#f2efe6'
SEA = 0
TOWER = 86 * K, 10 * K     # the middle of the climb


def plan():
    c = [(0, 0, 4, 0, 'line'), (0, 44, 4, 26, 'shore'), (16, 76, 5, 12, 'barge'), (8, 100, 6, 12, 'rise'), (28, 126, 8, 14, 'booster'),
         (58, 132, 8.5, 40, 'belly'), (86, 120, 8, 9, 'tanks'), (104, 96, 7, 7, 'tank1'), (86, 78, 5.5, 5, 'tank2'), (100, 58, 4.5, 6, 'tank3'),
         (99.5, 38, 4, 30, 'foot')]
    c = [(x * K, z * K, h * K, r * K, name) for x, z, h, r, name in c]
    c += circle(TOWER[0], TOWER[1], 13500, 90, 630, 4000, 17500, 'climb')
    c += [(x * K, z * K, h * K, r * K, name) for x, z, h, r, name in
          [(72.5, 24, 17.6, 0, 'top'), (72.5, 76, 7.2, 0, 'deck'), (72, 92, 7, 7.5, 'pin'), (55, 92, 6.5, 7.5, 'pin2'), (54, 58, 3.5, 24, 'swell'),
           (46, 26, 3, 20, 'trough'), (52, -4, 4, 14, 'turn'), (34, -32, 5, 16, 'back'), (4, -46, 4, 14, 'home')]]
    r = Road(c, smoothing=1000, max_bank=20)
    r.jump('shore+16000', 7800, 1200)
    r.jump('top+9000', 21000, 10000, 500)
    for p, w in (('top', 3500), ('top+20000', 5200), ('pin2', 5200), ('swell-12000', 3500), ('tank2-9000', 3500), ('tank2', 4300), ('tank3', 4300),
                 ('tank3+9000', 3500)):
        r.width(p, w)
    r.pit_lane('home+7000', 'line-13000')
    return r.build()


# ---- pictures ----

def brushed(w, h, base, seed, rings=0, shine=.25):
    p = canvas(w, h, base)
    p = p * (1 + (noise(w, h, 6, seed, 2, (10, .4)) - .5)[:, :, None] * .16)
    p = p * (1 + (noise(w, h, w / 2, seed + 1, 2) - .5)[:, :, None] * shine)
    if rings:
        y = np.arange(h) % rings
        p[y == 0] *= .62
        p[y == 1] *= 1.18
    return grain(p, .025, seed)


def hexes(w, h, size, seed, a='#1b1c22', b='#2b2d36', seam='#08080a'):
    """Six-sided heat tiles."""
    y, x = np.mgrid[0:h, 0:w].astype(float)
    row = h / max(1, round(h / (size * .866 * 2)))      # two rows
    col = w / max(1, round(w / size))
    best, second, which = np.full((h, w), 1e9), np.full((h, w), 1e9), np.zeros((h, w), int)
    n = 0
    for j in range(-1, int(h / (row / 2)) + 2):
        for i in range(-1, int(w / col) + 2):
            cx, cy = (i + (j % 2) * .5) * col, j * row / 2
            d = np.hypot(x - cx, (y - cy))
            closer = d < best
            second = np.where(closer, best, np.minimum(second, d))
            which = np.where(closer, (i % int(round(w / col))) * 31 + (j % int(round(h / (row / 2)))) * 7, which)
            best = np.where(closer, d, best)
    rng = np.random.default_rng(seed)
    tone = rng.random(997)[which % 997]
    p = mix(canvas(w, h, a), b, tone)
    return mix(p, seam, np.clip(1.4 - (second - best), 0, 1))


def lattice(w, h, bar, colour, seed, cross=True, frame=True):
    """A truss, as (picture, alpha)."""
    def draw(d):
        if frame:
            d.rect(0, 0, bar * 1.3, h), d.rect(w - bar * 1.3, 0, w, h), d.rect(0, 0, w, bar), d.rect(0, h - bar, w, h)
        if cross:
            d.line([(0, 0), (w, h)], bar), d.line([(w, 0), (0, h)], bar)
    a = mask(w, h, draw)
    p = canvas(w, h, colour) * (.75 + .5 * noise(w, h, 10, seed))[:, :, None]
    y, x = np.mgrid[0:h, 0:w]
    p = p * (1 - .25 * ((x + y) % 5 == 0))[:, :, None]
    return p, a


def sign(w, h, text, back, ink, height=None, seed=1, stripe=None, slant=.12):
    p = canvas(w, h, back) * (.86 + .28 * noise(w, h, 18, seed))[:, :, None]
    if stripe:
        p = mix(p, stripe, mask(w, h, lambda d: (d.rect(0, 0, w, 3), d.rect(0, h - 3, w, h))))
    return grain(mix(p, ink, written(w, h, text, height, slant=slant)), .03, seed)


def flame(w, h, a, b, seed):
    y, x = np.mgrid[0:h, 0:w]
    v = (y + .5) / h
    r = np.abs((x + .5) / w - .5) * 2 / np.clip(.25 + v * .9 - v * v * .5, .1, 1)
    f = np.clip(1 - r, 0, 1) ** 1.2 * np.clip(1.15 - v, 0, 1) ** .9
    f = f * (.7 + .5 * noise(w, h, 9, seed, 2, (.7, 2)))
    return np.clip(mix(canvas(w, h, b), a, np.clip(f * 1.6 - .35, 0, 1)) * f[:, :, None] * 1.5, 0, 1)


def pictures(t):
    base = roads.surface(STEEL, 1, 3, .10, .10, '#3a3e48', .6)
    dark = hexes(128, 128, 18, 5)
    accent, line = ORANGE, WHITE

    def ground(k):
        p = roads.surface(STEEL, 10 + k, 3, .10, .10, '#3a3e48', .7, .16)
        # welds across every third
        for y in (42, 85):
            p[y] *= .72
            p[y + 1] = np.clip(p[y + 1] * 1.14, 0, 1)
        return p

    def with_hexes(p, shape):
        return p * (1 - shape[:, :, None]) + dark * shape[:, :, None]
    t.tile('road', roads.slanted(ground(0), 0, .24, accent, 1))
    p = with_hexes(ground(1), mask(128, 128, lambda d: d.rect(100, 0, 128, 128)))
    t.tile('road2', roads.edge(roads.slanted(p, 0, .24, line, 2), line, .025, .76, 3))
    t.tile('road3', with_hexes(roads.slanted(ground(2), 0, .24, accent, 4), mask(128, 128, lambda d: d.poly([(0, 128), (128, 86), (128, 128)]))))
    t.tile('road4', with_hexes(ground(3), mask(128, 128, lambda d: d.poly([(0, 0), (128, 0), (128, 14), (0, 58)]))))
    t.tile('road5', ground(4))
    # the sections before a gap: the platform's edge is painted
    p = mix(ground(5), '#e8b41e', mask(128, 128, lambda d: [d.poly([(k * 32 - 128, 128), (k * 32 - 112, 128), (k * 32 + 16, 0), (k * 32, 0)])
                                                            for k in range(0, 9)]) * .95)
    t.tile('lip', p)
    t.tile('start', roads.start('#f4f2ea', BLACK, 6))
    t.tile('grid', roads.grid(ground(6), WHITE, ORANGE, 7))
    t.tile('speed', roads.speed_pad(8))
    t.tile('weapon', roads.weapon_pad(9))
    t.tile('pit', roads.pit(10))

    def low(k, block, text=None, right=False, ink=WHITE):
        p = brushed(128, 128, '#b4b9c4', 30 + k, 0, .2)
        p[:14] = rgb(BLACK) * 1.2
        if block:
            p = mix(p, block, mask(128, 128, lambda d: d.poly([(0, 34), (52, 34), (78, 112), (26, 112)])))
        if text:
            p = mix(p, ORANGE, mask(128, 128, lambda d: d.rect(0, 30, 128, 112)))
            p = mix(p, ink, written(128, 128, text, 44, 1.0, .06))
        p[116:] *= .55
        for x in range(8, 128, 16):
            p[6:9, x:x + 3] = rgb('#ffd890') if (x // 16) % 2 == 0 else p[6:9, x:x + 3]
        return on_wall(p, right)
    t.tile('wall', low(0, ORANGE))
    t.tile('wall2', low(1, BLACK))
    t.tile('wallL', low(2, None, 'S-ZERO'))
    t.tile('wallR', low(2, None, 'S-ZERO', True))
    p = canvas(128, 128, BLACK)
    for k in range(4):
        p[30:98, k * 32 + 4:k * 32 + 22] = rgb('#ffb050' if k % 2 else ORANGE)
        p[44:84, k * 32 + 8:k * 32 + 18] = rgb('#fff0c8' if k % 2 else '#ffc080')
    t.tile('kerb', on_wall(p))
    # inside the booster: ring frames and stringers
    p = brushed(128, 128, '#8d8f98', 40, 0, .3)
    for x in range(0, 128, 32):
        p[:, x:x + 5] *= .5
        p[:, x + 5:x + 7] = np.clip(p[:, x + 5:x + 7] * 1.5, 0, 1)
    for y in range(0, 128, 16):
        p[y:y + 2] *= .7
    q = p.copy()
    q[52:76] = rgb('#ffc070')
    q[56:72] = rgb('#fff2d0')
    q[50:52] = q[76:78] = .06
    t.tile('barrel', on_wall(p))
    t.tile('barrel2', on_wall(q))

    s = {}
    s['steel'] = t.texture('steel', brushed(64, 128, '#a9aebb', 50, 32, .35))
    p = hexes(64, 128, 12, 51)
    s['hex'] = t.texture('hex', p)
    hull = panels(64, 64, 52, 8, 1, 4, .16)
    p = canvas(64, 64, '#5d626e') * hull[0][:, :, None]
    p = mix(bevel(p, hull[1], .3), '#1c1e24', (1 - hull[1]) * .7)
    s['hull'] = t.texture('hull', grain(p, .05, 5))
    p = mix(canvas(64, 32, '#d8b020'), BLACK, mask(64, 32, lambda d: [d.poly([(k * 32 - 32, 32), (k * 32 - 16, 32), (k * 32 + 16, 0), (k * 32, 0)])
                                                                    for k in range(4)]))
    s['hazard'] = t.texture('hazard', grain(p, .08, 6))
    p, a = lattice(64, 64, 6, '#8a8f9c', 53)
    s['truss'] = t.texture('truss', p, kind='cut', alpha=a)
    p, a = lattice(64, 64, 6, '#c8501c', 54)
    s['trussred'] = t.texture('trussred', p, kind='cut', alpha=a)
    a = mask(64, 64, lambda d: [d.line([(k * 16 - 64, 0), (k * 16, 64)], 3) for k in range(9)] + [d.line([(k * 16, 0), (k * 16 - 64, 64)], 3) for k in range(9)]
             + [d.rect(0, 0, 64, 5), d.rect(0, 59, 64, 64), d.rect(0, 0, 5, 64), d.rect(59, 0, 64, 64)])
    s['fin'] = t.texture('fin', canvas(64, 64, '#777c88') * (.7 + .6 * noise(64, 64, 12, 7))[:, :, None], kind='cut', alpha=a)
    p = canvas(64, 64, '#6b4a34') * (.6 + .8 * noise(64, 64, 14, 8, 2, (4, .5)))[:, :, None]
    p *= np.linspace(1.35, .5, 64)[:, None, None]
    s['bell'] = t.texture('bell', p)
    s['flameblue'] = t.texture('flameblue', flame(32, 64, '#ffffff', '#4a78ff', 9), kind='glow')
    s['flame'] = t.texture('flame', flame(64, 128, '#fff6d8', '#ff7a1e', 10), kind='glow')
    s['halo'] = t.texture('halo', halo(64, '#ffb060', 2.2), kind='glow')
    s['haloblue'] = t.texture('haloblue', halo(32, '#6a90ff', 2.0), kind='glow')
    s['red'] = t.texture('red', halo(32, '#ff2010', 1.6, .3), kind='glow', own=True)
    y, x = np.mgrid[0:64, 0:64]
    n = noise(64, 64, 16, 11, 4, (2.2, .7))
    p = mix(canvas(64, 64, '#12384a'), '#3c7a86', np.clip(n * 1.6 - .5, 0, 1))
    p = mix(p, '#f8c890', np.clip((noise(64, 64, 7, 12, 3, (3, .6)) - .74) * 7, 0, 1) * .85)
    s['sea'] = t.texture('sea', p, dither=.9)
    p = canvas(64, 64, '#a9adb9') * (.85 + .3 * noise(64, 64, 24, 13))[:, :, None]
    p[:, ::32] *= .62
    p[::32] *= .62
    p = mix(p, '#1c2434', mask(64, 64, lambda d: [d.rect(5 + i * 32, 9 + j * 32, 28 + i * 32, 23 + j * 32) for i in range(2) for j in range(2)]))
    p[9:23, 5:28] = rgb('#ffc878')
    p[41:55, 37:60] = rgb('#d88a4c')
    p[:, 16:18] *= .7
    p[:, 48:50] *= .7
    p[60:] = mix(p[60:], ORANGE, .8)
    s['block'] = t.texture('block', p)
    s['white'] = t.texture('white', brushed(64, 64, '#d8d8d4', 14, 0, .3))
    s['board1'] = t.texture('board1', sign(128, 32, 'STARBASE ZERO', BLACK, WHITE, 15, 1, ORANGE))
    s['board2'] = t.texture('board2', sign(128, 32, 'MAX-Q ENERGY', ORANGE, WHITE, 15, 2, BLACK))
    s['board3'] = t.texture('board3', sign(128, 32, 'HOT STAGE >>', '#1f3f8c', '#ffe9b0', 15, 3, WHITE))
    s['board4'] = t.texture('board4', sign(128, 32, 'FULL STACK', WHITE, BLACK, 17, 4, ORANGE))
    for k in range(1, 9):
        s['count%d' % k] = t.texture('count%d' % k, sign(64, 32, 'T-%d' % k, BLACK if k > 3 else '#c02a10', '#ffd890' if k > 3 else WHITE, 23, 20 + k, ORANGE))
    s['liftoff'] = t.texture('liftoff', sign(128, 32, 'LIFT OFF', ORANGE, WHITE, 21, 30, WHITE))
    s['number'] = t.texture('number', sign(64, 64, '07', WHITE, BLACK, 40, 5))
    p = canvas(64, 32, BLACK)
    for y0 in range(3, 32, 7):
        for x0 in range(3, 64, 7):
            p[y0:y0 + 4, x0:x0 + 4] = rgb('#fff2cc')
    s['lamps'] = t.texture('lamps', p)
    p = canvas(64, 32, '#23262e') * (.7 + .6 * noise(64, 32, 8, 15))[:, :, None]
    rng = np.random.default_rng(5)
    for _ in range(170):
        x0, y0 = rng.integers(0, 62), rng.integers(0, 30)
        p[y0:y0 + 2, x0:x0 + 2] = rgb(rng.choice(['#e8641e', '#f2efe6', '#4a78c8', '#c8b090', '#802818']))
    s['crowd'] = t.texture('crowd', p)
    p = canvas(64, 32, '#c4c4c8') * (.85 + .3 * noise(64, 32, 16, 19))[:, :, None]
    p[:, ::4] *= .6
    p[:3] = p[-3:] = .3
    s['crate'] = t.texture('crate', p)
    s['gull'] = t.texture('gull', canvas(16, 16, '#f4f0e8'), kind='cut', alpha=mask(16, 16, lambda d: d.poly([(0, 2), (8, 7), (16, 2), (9, 13), (7, 13)])))
    return s


def paint_sky(t):
    sun = (118, 5)

    def paint(az, el, u, v):
        p = sky.gradient(el, [(-8, '#c98a78'), (-1.2, '#ffb684'), (.8, '#ffc98e'), (5, '#f7a987'), (11, '#cf8a9c'), (20, '#8a78ac'), (31, '#4f5f9e'), (42, '#2e4486')])
        d = sky.disc(az, el, sun, 60)
        p = p + np.clip(1 - d, 0, 1)[:, :, None] ** 2 * rgb('#ff9a40') * .55
        w, h = az.shape[1], az.shape[0]
        # long flat clouds, lit from below where the sun is
        n = noise(w, h, 150, 3, 6, (1.7, .23), .56)
        band = np.exp(-((el - 12) / 9) ** 2) + .5 * np.exp(-((el - 28) / 7) ** 2)
        c = np.clip((n - .56 + band * .14) * 5, 0, 1) * np.clip(band * 1.3, 0, 1)
        under = np.clip((np.roll(n, 5, 0) - n) * 9 + .5, 0, 1)
        lit = mix(mix(canvas(w, h, '#6a5a86'), '#c06a78', np.clip(1 - el / 24, 0, 1)), '#ffd0a0', under * np.clip(1.25 - d * .5, .2, 1))
        p = mix(p, lit, c * .9)
        p = mix(p, '#fff4d8', np.clip((1 - sky.disc(az, el, sun, 2.6)) * 5, 0, 1))
        p = p + (np.clip(1 - sky.disc(az, el, sun, 9), 0, 1)[:, :, None] ** 2) * rgb('#ffe0a0') * .7
        # the sea to the horizon, the sun's road on it
        n2 = noise(w, h, 30, 9, 4, (3, .25))
        sea = mix(sky.gradient(el, [(-8, '#255064'), (-1.4, '#7c8088'), (-.7, '#c89a88')]), '#ffd8a0',
                  np.clip(n2 * 2 - .9, 0, 1) * np.clip(1.1 - np.abs((az - sun[0] + 180) % 360 - 180) / 16, 0, 1))
        return mix(p, sea, np.clip((-.6 - el) * 6, 0, 1))
    sky.panorama(t, paint, -9, 42, zenith='#22346e', below='#255064')


# ---- models ----

def rocket(m, s, at, r=900, booster=True, ship=True, heading=0.0, flaps=True):
    """A whole stack, or a part of it, standing at a point; returns its height."""
    m.move(at, heading)
    y = 0
    if booster:
        m.lathe([(r, 0), (r, 3600), (r, 7200), (r, 10800)], 12, s['steel'], 1.0, around=2)
        for k in range(4):
            a = math.radians(45 + 90 * k)
            c, d = math.cos(a), math.sin(a)
            p, q = V(c, 0, d) * r, V(c, 0, d) * (r + 1300)
            w = V(-d, 0, c) * 650
            m.face([p + w + V(0, 10300, 0), q + w + V(0, 10300, 0), q - w + V(0, 10300, 0), p - w + V(0, 10300, 0)], s['fin'], both=True)
        m.lathe([(r * 1.02, 10800), (r * 1.02, 11300)], 12, s['hull'], .6, around=4)
        y = 11300
    if ship:
        for start, tex in ((0, 'steel'), (180, 'hex')):
            m.move(V(*at) + V(0, y, 0), heading)
            m.lathe([(r, 0), (r, 3000), (r, 6000)], 6, s[tex], 1.0 if tex == 'steel' else 1.3, around=1, start=start, sweep=180)
            m.lathe([(r, 6000), (r * .92, 7100), (r * .68, 8200), (r * .34, 9000), (0, 9300)], 6, s[tex], 1.0 if tex == 'steel' else 1.3, around=1,
                    start=start, sweep=180)
        if flaps:
            for side in (-1, 1):
                for foot, top, out in ((100, 2100, 1200), (6300, 7500, 780)):
                    p = [(side * r * .1 * 0, 0, 0)]
                    a, b, c, d = V(0, foot, side * r * .97), V(0, foot, side * (r + out)), V(0, top * .6 + foot * .4, side * (r + out)), V(0, top, side * r * .9)
                    m.face([d, c, b, a], s['hex'], both=True, colour=1.3)
        y += 9300
    return y


def tower(m, s, at, heading, height=24000, w=1900):
    """A launch tower: four truss sides, floors, a mast, and its two arms at 2/3 of the way up."""
    m.move(at, heading)
    n = int(height / (w * 1.25))
    for k in range(n):
        y0, y1 = height * k / n, height * (k + 1) / n
        for a, b in (((-w, -w), (w, -w)), ((w, -w), (w, w)), ((w, w), (-w, w)), ((-w, w), (-w, -w))):
            m.face([(a[0], y1, a[1]), (b[0], y1, b[1]), (b[0], y0, b[1]), (a[0], y0, a[1])], s['truss'], both=True, colour=1.0)
        if k % 2:
            m.box(-w * 1.02, w * 1.02, y0 - 120, y0 + 120, -w * 1.02, w * 1.02, s['hull'], sides='lrfbtu')
    m.box(-w * .45, w * .45, 0, height, -w * .45, w * .45, s['steel'], tile=(1900, 3800), sides='lrfb', colour=.8)
    m.box(-w * 1.1, w * 1.1, height, height + 700, -w * 1.1, w * 1.1, s['hazard'], sides='lrfbt')
    m.box(-90, 90, height + 700, height + 5200, -90, 90, s['hull'], sides='lrfb')


def arms(m, s, at, heading, y, length=8200, spread=13, w=1900):
    for side in (-1, 1):
        m.move(V(*at) + V(0, y, 0), heading + side * spread)
        for k in range(4):
            z0, z1 = w + length * k / 4, w + length * (k + 1) / 4
            for x in (side * 1350 - 260, side * 1350 + 260):
                m.face([(x, 900, z0), (x, 900, z1), (x, -300 + 180 * k, z1), (x, -300 + 180 * (k - 1), z0)], s['trussred'], both=True)
            m.face([(side * 1350 - 260, 900, z1), (side * 1350 + 260, 900, z1), (side * 1350 + 260, 900, z0), (side * 1350 - 260, 900, z0)], s['hull'], both=True)
        m.face([(side * 1350 - 260, 900, w + length), (side * 1350 + 260, 900, w + length), (side * 1350 + 260, 240, w + length),
                (side * 1350 - 260, 240, w + length)], s['hazard'], both=True)


def flood(m, s, at, heading, height=5200):
    """A lamp mast looking the way of its heading."""
    m.move(at, heading)
    m.box(-90, 90, 0, height, -90, 90, s['hull'], sides='lrfb', taper=.7)
    m.move(V(*at) + V(0, height, 0), heading, pitch=-22)
    m.box(-900, 900, 0, 900, -90, 90, s['hull'], sides='lrbtu')
    m.face([(900, 900, 95), (-900, 900, 95), (-900, 0, 95), (900, 0, 95)], s['lamps'], lit=False, colour=1.6)


def tank(m, s, at, r, h, tex='white', colour=1.0):
    m.move(at)
    m.lathe([(r, 0), (r, h * .5), (r, h)], 10, s[tex], colour, around=2)
    m.lathe([(r, h), (r * .72, h + r * .38), (0, h + r * .55)], 10, s[tex], colour, around=1)


def pod(m, s, line, side, reach, glow):
    """An engine that holds the platform up, on a strut from its side: a bell, its flame, and a steering fin above."""
    x = V(line.out[0], 0, line.out[2]) * side
    x = unit(x)
    z = np.cross(x, V(0, 1, 0))
    root = line.mid + x * (np.linalg.norm(line.right - line.left) / 2 + 700) - V(0, 500, 0)
    hub = root + x * reach - V(0, 300, 0)
    m.move((0, 0, 0))
    strut(m, root, hub, (420, 700), s['hull'], 1.0, 900)
    m.move(hub)
    m.lathe([(520, 900), (560, 200), (480, -200)][::-1], 8, s['steel'], 1.0, around=1)
    m.lathe([(0, 1250), (520, 900)][::-1], 8, s['hex'], 1.4)
    m.lathe([(760, -1500), (640, -1000), (300, -200)], 8, s['bell'], 1.2, around=1, both=True)
    m.frame(hub, x, V(0, 1, 0), z)
    m.face([(560, 1050, 750), (2000, 1050, 750), (2000, 1050, -750), (560, 1050, -750)], s['fin'], both=True)
    glow.append((hub - V(0, 1500, 0), x, z))


def make():
    road = plan()
    light = Light(sun=(.80, .30, -.42), sun_colour=(1.15, .80, .52), sky=(.46, .47, .68), ground=(.40, .33, .32))
    t = Track('STARBASE ZERO', 'starbase', 1, 0, road, light)
    t.text = 'A FLOATING ROCKET BASE: PROTOTYPE'
    t.seconds = 21, 24, 21
    t.menu_colours = ((.95, .45, .12), (.45, .48, .56), (.86, .88, .95), (1, .8, .1))
    s = pictures(t)
    paint_sky(t)

    # ---- the road's look ----
    roads.lay(road)
    for lane in road.lanes:
        for sec in lane['sections'][:2] + lane['sections'][-2:]:
            sec.tiles = ['road5'] * 2
    walls = [Profile([(0, 0), (420, 520)], ['wall']), Profile([(0, 0), (420, 520)], ['wall2'])]
    named = Profile([(0, 0), (420, 520)], ['wallL'], right=['wallR'])
    for i, sec in enumerate(road.sections):
        sec.profile = named if i % 9 == 4 else walls[i // 2 % 2]
    # the climb: only a low kerb on the inside, so that the rocket is in sight all the way up
    for sec in road.span('climb0-3000', 'climb11'):
        i = sec.profile
        sec.profile = Profile([(0, 0), (380, 300)], ['wallL' if i is named else 'wall2'], right=['kerb'], right_points=[(0, 0), (260, 130)])
    # through the booster
    barrel = Profile([(0, 0), (950, 1500), (-350, 3150)], ['barrel2', 'barrel', 'barrel'], roof=True)
    inside = [road.index('booster+9000'), road.index('tanks-9000')]
    for i in range(inside[0], inside[1] + 1):
        road.sections[i].profile = barrel
        road.sections[i].light = .62
    for i, sec in enumerate(road.sections[:road.main]):
        if sec.flags & 1:
            for k in (0, 1):
                road.sections[i - k].tiles = ['lip'] * 2
    road.grid()
    for p, side in (('line+9000', 'l'), ('line+30000', 'r'), ('barge+8000', 'r'), ('booster+12000', 'l'), ('booster+30000', 'r'), ('tank2+6000', 'r'),
                    ('climb0', 'r'), ('climb3', 'r'), ('climb6', 'r'), ('climb9', 'r'), ('top', 'b'), ('top+5400', 'b'), ('pin2+9000', 'l'),
                    ('trough-9000', 'r'), ('turn+12000', 'r')):
        road.speed(p, side, 2)
    for p, side in (('line+20000', 'r'), ('rise', 'l'), ('booster+21000', 'l'), ('tank1', 'l'), ('foot-6000', 'l'), ('climb5', 'l'), ('deck', 'r'), ('swell-6000', 'l'), ('turn-9000', 'l'),
                    ('back-9000', 'l')):
        road.weapon(p, side)

    # ---- the platforms: a hull under the road ----
    jumps = [i for i in range(road.main) if road.sections[i].flags & 1]
    ends = []
    for a, b in zip(jumps[-1:] + jumps[:-1], jumps):
        first = (a + 1) % road.main
        ends.append((first, b))
    glows = []
    clear = place.Clear(road)
    for n, (a, b) in enumerate(ends):
        count = (b - a) % road.main + 1
        ids = [(a + k) % road.main for k in range(count)]
        # sides and belly, a model each eight sections
        for g in range(0, count, 6):
            m = t.model('hull%d.%d' % (n, g // 6))
            chunk = ids[g:g + 6]
            for i0 in range(0, len(chunk), 2):
                back, front = road.sections[chunk[i0]].back, road.sections[chunk[min(i0 + 1, len(chunk) - 1)]].front
                near_end = min(g + i0, count - 1 - g - i0)
                deep = 1500 if near_end > 5 else 700 + near_end * 130
                for side in (-1, 1):
                    q = lambda l, o, u: l.at(side, o, u)
                    lane = any(sec.left_open for sec in (road.sections[c] for c in chunk)) and side < 0
                    strips = [((420, 520), (900, 470), 'hazard', .9), ((900, 470), (820, -300), 'hull', 1), ((820, -300), (-500, -deep), 'hull', .8)]
                    for (o0, u0), (o1, u1), tex, c in strips:
                        if lane and tex == 'hazard':
                            continue
                        quad = [q(front, o1, u1), q(back, o1, u1), q(back, o0, u0), q(front, o0, u0)]
                        quad = quad if side < 0 else [quad[1], quad[0], quad[3], quad[2]]
                        if tex == 'hazard':
                            quad = [quad[3], quad[2], quad[1], quad[0]] if False else quad
                        m.tiled(quad, s[tex], 3560, 900, (1780, 900), c, both=tex == 'hazard')
                f0, f1 = front.at(-1, -500, -deep), front.at(1, -500, -deep)
                b0, b1 = back.at(-1, -500, -deep), back.at(1, -500, -deep)
                m.tiled([f0, f1, b1, b0], s['hull'], 2500, 3560, 1780, .55, both=True)
            if g == 0 or g + 6 >= count:
                l, z = (road.sections[ids[0]].back, 1) if g == 0 else (road.sections[ids[-1]].front, -1)
                for quad in ([l.at(-1, 820, -40), l.at(1, 820, -40), l.at(1, -500, -700), l.at(-1, -500, -700)],):
                    m.tiled(quad, s['hazard'], 4000, 600, (1000, 600), 1.0, both=True)
        # its engines
        every = 11
        for k in range(4, count - 3, every):
            i = ids[k]
            line = road.sections[i].back
            m = t.model('pod%d.%d' % (n, k // every))
            for side in (-1, 1):
                edge = np.linalg.norm(line.right - line.left) / 2
                far = clear.reach(road.sections[i].s, side, edge, edge + 6000, 1500, 5000)
                if (side < 0 and any(lane['sections'][0].s - 6000 < road.sections[i].s < lane['sections'][-1].s + 6000 for lane in road.lanes)) or \
                        far < edge + 3000:
                    continue
                pod(m, s, line, side, 1900, glows)
    m, last = None, None
    for at, x, z in glows:
        if last is None or np.linalg.norm(at - last) > 24 * K:
            last = at
            m = t.model('fire%d' % len(t.models), light=False)
        for _ in (0,):
            for a in (x, z):
                m.face([at - a * 620, at + a * 620, at + a * 700 - V(0, 3600, 0), at - a * 700 - V(0, 3600, 0)], s['flameblue'], both=True, glow=True)

    # ---- the sea ----
    pts = np.array([sec.centre for sec in road.sections])
    mid = (pts.min(0) + pts.max(0)) / 2

    def far(p):
        return np.clip((math.hypot(p[0] - mid[0], p[2] - mid[2]) - 90 * K) / (110 * K), 0, 1)
    cell, size = 24 * K, 11
    haze = V(1.7, 1.5, 1.45)
    for gi in range(-size, size, 2):
        for gj in range(-size, size, 2):
            m = t.model('sea%d.%d' % (gi, gj), light=False)
            for i in range(gi, gi + 2):
                for j in range(gj, gj + 2):
                    x, z = mid[0] + i * cell, mid[2] + j * cell
                    q = [V(x, SEA, z + cell), V(x + cell, SEA, z + cell), V(x + cell, SEA, z), V(x, SEA, z)]
                    if min(far(p) for p in q) >= 1:
                        continue
                    cs = np.array([V(.95, .95, 1.0) * (1 - far(p)) + haze * far(p) for p in q])
                    m.tiled(q, s['sea'], cell, cell, 12 * K if min(far(p) for p in q) < .5 else None, cs)

    # ---- the assembly bay by the start: high bays, a rocket half out of one, stands, masts ----
    f = lambda p, side, up=0: place.frame(road, p, side, up)
    head = place.heading(road, 0)

    def barge(name, x, z, w, d, h=1500, heading=0.0):
        m = t.model(name)
        m.move((x, SEA - 300, z), heading)
        m.box(-w, w, 0, h, -d, d, s['hull'], tile=3000, top=s['white'], sides='lrfbt', colour=.9)
        for sx in (-1, 1):
            m.box(sx * w - 60, sx * w + 60, h, h + 300, -d, d, s['hazard'], tile=(1500, 300), sides='lrt')
        return m, V(x, SEA - 300 + h, z)
    m, deck = barge('bay', 16 * K, 2 * K, 6.5 * K, 15 * K, 3600)
    for k, (z, h) in enumerate(((-10, 13), (-1.5, 16), (7.5, 11))):
        b = t.model('bay%d' % k)
        b.move(deck + V(1500, 0, z * K))
        b.box(-3800, 3800, 0, h * K, -3900, 3900, s['block'], tile=5200, top=s['hull'], sides='lrfbt')
        # its doors: an opening to the road, lit, with a hull inside
        b.face([(-3820, h * 800, 2300), (-3820, h * 800, -2300), (-3820, 0, -2300), (-3820, 0, 2300)], None, None, (.16, .12, .12), lit=False)
        b.box(-3990, -3810, h * 800, h * 880, -2500, 2500, s['hazard'], tile=(1250, 800), sides='lfbtu')
        rocket(b, s, deck + V(-1500 - (k == 1) * 2600, 0, z * K), 950, k == 2, k != 2, 90)
        b.move(deck + V(1500, h * K, z * K))
        b.face([(-3830, -300, 3000), (-3830, -300, -3000), (-3830, -1700, -3000), (-3830, -1700, 3000)], s[('board1', 'board2', 'board4')[k]], lit=False, colour=1.2)
    # the stand on the left of the start
    m = t.model('stand')
    for k in range(5):
        at, x, y, z = f('line+2200', -5200, 0)
        m.frame(at + z * (k * 3200 - 9000), x, y, z)
        for j in range(4):
            y0 = 400 + j * 750
            m.face([(-1100 * (j + 1), y0 + 750, -1500), (-1100 * (j + 1), y0 + 750, 1500), (-1100 * j, y0, 1500), (-1100 * j, y0, -1500)], s['crowd'], colour=1.25)
        m.box(-4600, -4400, -4200, 5200, -1500, 1500, s['hull'], tile=3000, sides='lrfb')
        m.face([(-4500, 5300, 1500), (400, 4500, 1500), (400, 4500, -1500), (-4500, 5300, -1500)], s['white'], both=True)
        m.box(-4400, 0, -900, 380, -1500, 1500, s['hull'], tile=2000, sides='lrfbu')
        m.face([(300, 4900, 1500), (300, 4900, -1500), (300, 4200, -1500), (300, 4200, 1500)][::-1], s[('board4', 'board1', 'board3', 'board2', 'board1')[k]], lit=False, colour=1.2, both=True)
    # gantries over the road
    for n, (p, board) in enumerate((('line+400', 'board1'), ('barge+9000', 'board3'), ('tanks+8000', 'board2'), ('foot-10000', 'board4'), ('top+3000', 'liftoff'), ('trough', 'board2'), ('back+15000', 'board4'))):
        m = t.model('gantry%d' % n)
        at, x, y, z = f(p, 0)
        half = np.linalg.norm(road.line_at(road.s(p)).right - road.line_at(road.s(p)).left) / 2 + 700
        m.frame(at, x, y, z)
        for sx in (-1, 1):
            m.box(sx * half - 200, sx * half + 200, -900, 4300, -260, 260, s['steel'], sides='lrfb')
        for k in range(4):
            x0, x1 = -half + half * k / 2, -half + half * (k + 1) / 2
            m.face([(x0, 4600, 200), (x1, 4600, 200), (x1, 3300, 200), (x0, 3300, 200)], s['trussred'], both=True)
        m.face([(-half * .8, 4500, -220), (half * .8, 4500, -220), (half * .8, 3300, -220), (-half * .8, 3300, -220)], s[board], lit=False, colour=1.25)
        m.face([(half * .8, 4500, 260), (-half * .8, 4500, 260), (-half * .8, 3300, 260), (half * .8, 3300, 260)], s['hull'])
        m.box(-half, half, 4600, 4800, -260, 260, s['hazard'], tile=(1000, 400), sides='fbtu')

    # ---- the launch tower, inside the climb, and the rocket that stands by it ----
    m, deck = barge('pad', TOWER[0], TOWER[1], 6800, 6800, 3000, 45)
    base, stand = deck + V(3300, 0, -2600), deck + V(-1500, 0, 1900)
    m = t.model('tower')
    tower(m, s, base, math.degrees(math.atan2(stand[0] - base[0], stand[2] - base[2])), 24000)
    m = t.model('arms')
    arms(m, s, base, math.degrees(math.atan2(stand[0] - base[0], stand[2] - base[2])), 17600, 7200)
    m = t.model('stack')
    m.move(stand)
    m.lathe([(1900, 0), (1550, 1500)], 8, s['hazard'], 1.0, around=4)
    rocket(m, s, stand + V(0, 1500, 0), 1250, True, True, 200)
    for k, (x, z) in enumerate(((5600, 5600), (-5600, 5600), (-5600, -5600), (5600, -5600))):
        m = t.model('mast%d' % k)
        flood(m, s, deck + V(x, 0, z), math.degrees(math.atan2(stand[0] - deck[0] - x, stand[2] - deck[2] - z)), 7600)

    # the climb's service cranes: a mast outside the road, its arm over it to the rocket, and the count
    a, b = road.s('climb0'), road.s('climb11')
    for k in range(8):
        m = t.model('crane%d' % k)
        at, x, y, z = place.frame(road, None, s=a + (b - a) * (k + .15) / 8)
        m.frame(at, x, y, z)
        half = 1750
        m.box(-half - 1250, -half - 750, -1400, 5600, -260, 260, s['steel'], tile=(500, 1800), sides='lrfb')
        m.box(-half - 1500, -half - 500, 5600, 6300, -500, 500, s['hazard'], tile=(1000, 700), sides='lrfbt')
        for i in range(5):
            x0, x1 = -half - 750 + i * 1700, -half - 750 + (i + 1) * 1700
            for z0 in (-260, 260):
                m.face([(x0, 5300, z0), (x1, 5300, z0), (x1, 4100 + i * 90 + 90, z0), (x0, 4100 + i * 90, z0)], s['trussred'], both=True)
        x1 = -half - 750 + 5 * 1700
        m.box(x1 - 200, x1 + 700, 3900, 5400, -520, 520, s['hull'], tile=900)
        m.face([(-half - 4200, 5200, 0), (-half - 1250, 5200, 0), (-half - 1250, 4300, 0), (-half - 4200, 4300, 0)], s['trussred'], both=True)
        m.box(-half - 5000, -half - 4000, 3700, 5300, -500, 500, s['hazard'], tile=(1000, 800))
        # the count hangs from the arm, over the inside line; its lamps
        m.face([(-2500, 4500, -400), (300, 4500, -400), (300, 3050, -400), (-2500, 3050, -400)], s['count%d' % (8 - k)], lit=False, colour=1.4)
        m.face([(300, 4500, -330), (-2500, 4500, -330), (-2500, 3050, -330), (300, 3050, -330)], s['hull'])
        lamp = t.model('cranelamp%d' % k, light=False)
        lamp.frame(at, x, y, z)
        lamp.face([(-half - 1700, 7200, -20), (-half - 300, 7200, -20), (-half - 300, 5800, -20), (-half - 1700, 5800, -20)], s['red'], both=True, glow=True, colour=1.6)
        t.motion.blink(lamp, 8, 22, k * 4)

    # ---- the tank farm down the slalom ----
    n = 0
    for p, side in (('tank1-9000', -1), ('tank1+9000', 1), ('tank2-6000', 1), ('tank2', 1), ('tank2+13000', -1), ('tank3+3000', 1), ('tank3+15000', -1)):
        at, x, y, z = f(p, side * 9400)
        c = clear
        if c.edge(at[0], at[2]) < 5200:
            at, x, y, z = f(p, side * 12500)
        if c.edge(at[0], at[2]) < 4500:
            continue
        m, deck = barge('farm%d' % n, at[0], at[2], 4200, 4200, 2200, place.heading(road, p))
        m = t.model('tanks%d' % n)
        for k, (dx, dz) in enumerate(((-1900, -1900), (1900, -1700), (-1800, 1900), (1900, 1900))):
            tank(m, s, deck + V(dx, 0, dz), 1300, (5200, 3400, 4200, 6400)[(k + n) % 4], ('white', 'steel')[(k + n) % 2])
        m.move(deck)
        strut(m, (-1900, 900, -1900), (1900, 900, 1900), 260, s['trussred'], 1, 900)
        n += 1

    # ---- the booster lying across the road: its skin, its fins and its engines' end ----
    skin = []
    for i in range(inside[0], inside[1] + 1, 2):
        skin.append(road.sections[i].back)
    skin.append(road.sections[inside[1]].front)
    mids = [l.mid + l.up * 1350 for l in skin]
    m = t.model('booster')
    m.tube(mids, 3750, 14, s['steel'], None, 1.0, around=4)
    for end, turn in ((0, -1), (-1, 1)):
        l = skin[end]
        ahead = unit(np.cross(l.out, l.up)) * turn
        ring = lambda r, k, out=0: mids[end] + (l.out * math.sin(2 * math.pi * k / 14) + l.up * math.cos(2 * math.pi * k / 14)) * r + ahead * out
        for k in range(14):
            quad = [ring(3950, k, 260), ring(3950, k + 1, 260), ring(3950, k + 1, -500), ring(3950, k, -500)]
            m.face(quad, s['hazard'], both=True)
            quad = [ring(3950, k, 260), ring(3950, k + 1, 260), ring(3000, k + 1, 260), ring(3000, k, 260)]
            m.face(quad, s['hull'], both=True, colour=.8)
        for k in (2, 5, 9, 12):
            d = unit(ring(1, k) - mids[end])
            w = unit(np.cross(ahead, d)) * 1500
            at = mids[end] + d * 3900 - ahead * 1800
            m.face([at + d * 3000 + w, at + d * 3000 - w, at - w, at + w], s['fin'], both=True)

    # ---- far away: another tower at sea whose rocket goes up, a booster coming down, ships ----
    away = V(mid[0] - 116 * K, SEA, mid[2] + 66 * K)
    m, deck = barge('farpad', away[0], away[2], 9000, 9000, 6000)
    m = t.model('fartower')
    tower(m, s, deck + V(-5200, 0, 0), 90, 26000, 2300)
    m = t.model('launch', pivot=deck + V(1500, 1500, 0))
    rocket(m, s, deck + V(1500, 1500, 0), 1500, True, True, 200)
    fire = t.model('launchfire', light=False, pivot=deck + V(1500, 1500, 0))
    fire.move(deck + V(1500, 1500, 0))
    for a in ((1, 0, 0), (0, 0, 1)):
        a = V(*a)
        fire.face([a * -2300, a * 2300, a * 3400 - V(0, 15000, 0), a * -3400 - V(0, 15000, 0)], s['flame'], both=True, glow=True, colour=1.6)
        fire.face([a * -6500 + V(0, 5200, 0), a * 6500 + V(0, 5200, 0), a * 6500 - V(0, 7800, 0), a * -6500 - V(0, 7800, 0)], s['halo'], both=True, glow=True, colour=1.2)
    top = deck + V(1500, 1500, 0)
    path = [(0, 0), (150, 0), (210, 1500), (270, 6500), (330, 15500), (400, 32000), (480, 60000), (560, 98000), (640, 150000)]
    lean = lambda y: V(y * .10, y, -y * .22) + top
    t.motion.keys(m, [(a, lean(y), (0, 0, -y / 150000 * 14), True) for a, y in path] + [(641, lean(150000), None, False), (1500, lean(150000), None, False), (1501, top, None, True),
                                                                           (1800, top, None, True)])
    t.motion.keys(fire, [(0, top, None, False), (149, top, None, False)] + [(a, lean(y), (0, 0, -y / 150000 * 14), True) for a, y in path[1:]] +
                  [(641, lean(150000), None, False), (1800, top, None, False)])

    # a booster comes back to the ship under the landing, inside the turn
    m, deck = barge('ship', 63.5 * K, 78 * K, 5000, 9500, 4600)
    m = t.model('lander', pivot=deck)
    rocket(m, s, deck, 1050, True, False)
    fire = t.model('landerfire', light=False, pivot=deck)
    fire.move(deck)
    for a in ((1, 0, 0), (0, 0, 1)):
        a = V(*a)
        fire.face([a * -1000, a * 1000, a * 1500 - V(0, 6500, 0), a * -1500 - V(0, 6500, 0)], s['flame'], both=True, glow=True, colour=1.5)
    fall = [(0, 90000), (120, 58000), (240, 33000), (360, 15000), (450, 6200), (540, 1500), (600, 0)]
    t.motion.keys(m, [(a, deck + V(y * .3, y, y * .1), (0, 0, y / 90000 * 20)) for a, y in fall] + [(1500, deck, None, True), (1501, deck, None, False), (1560, deck + V(27000, 90000, 9000), None, False)])
    t.motion.keys(fire, [(0, deck + V(27000, 90000, 9000), None, False), (240, deck + V(9900, 33000, 3300), (0, 0, 7), True)] +
                  [(a, deck + V(y * .3, y, y * .1), (0, 0, y / 90000 * 20)) for a, y in fall[3:]] + [(601, deck, None, False), (1560, deck, None, False)])

    # a ship falls on its belly, turns upright on its engines and lands, in the middle of the lap
    m, deck = barge('pool', 27 * K, 50 * K, 5200, 5200, 2600, 20)
    for k in range(4):
        c, d = math.cos(k * math.pi / 2 + .78), math.sin(k * math.pi / 2 + .78)
        flood(t.model('poolmast%d' % k), s, deck + V(c * 6200, 0, d * 6200), math.degrees(math.atan2(-c, -d)), 5200)
    m = t.model('flipper', pivot=deck)
    rocket(m, s, deck, 1150, False, True, 90)
    fire = t.model('flipfire', light=False, pivot=deck)
    fire.move(deck)
    for a in ((1, 0, 0), (0, 0, 1)):
        a = V(*a)
        fire.face([a * -900, a * 900, a * 1300 - V(0, 5600, 0), a * -1300 - V(0, 5600, 0)], s['flame'], both=True, glow=True, colour=1.6)
    where = lambda x, y, z: deck + V(x, y, z)
    drop = [(0, where(-2000, 64000, -8000), (0, 0, 88)), (150, where(-2000, 42000, -6500), (0, 0, 90)), (290, where(-1500, 21000, -4200), (0, 0, 86)),
            (350, where(-900, 12500, -2600), (0, 0, 70)), (380, where(-500, 8600, -1500), (0, 0, 20)), (410, where(-200, 5200, -600), (0, 0, -9)),
            (470, where(0, 1700, 0), (0, 0, 0)), (520, where(0, 0, 0), (0, 0, 0))]
    t.motion.keys(m, drop + [(1300, where(0, 0, 0), None, False), (1360, where(-2000, 64000, -8000), None, False)])
    t.motion.keys(fire, [(0, where(0, 64000, 0), None, False)] + [(k[0], k[1], k[2], True) for k in drop[3:]] + [(521, where(0, 0, 0), None, False), (1360, where(0, 0, 0), None, False)])

    # an engine on its test stand, past the end of the road's straight: its flame lies over the water
    at = road.point(road.s('turn'), -15000)
    look = place.heading(road, 'turn')
    m, deck = barge('stands', at[0], at[2] - 4000, 4200, 6400, 3000, 0)
    m = t.model('teststand')
    m.move(deck, 0)
    for x in (-1700, 1700):
        m.box(x - 300, x + 300, 0, 8200, -3000, -2200, s['truss'], tile=1600, sides='lrfb')
        strut(m, (x, 0, 2600), (x, 7000, -2600), 420, s['trussred'], 1, 1200)
    m.box(-2300, 2300, 5400, 8200, -3400, -1800, s['hull'], tile=2400)
    m.box(-2500, 2500, 8200, 8700, -3600, -1600, s['hazard'], tile=(1400, 500))
    m.lathe([(1500, 1200), (1250, 2600), (560, 4200), (700, 5400)], 10, s['bell'], 1.3, around=2, both=True)
    m.face([(-2300, 7900, -1780), (2300, 7900, -1780), (2300, 6600, -1780), (-2300, 6600, -1780)], s['board2'], lit=False, colour=1.2)
    m.face([(2300, 7900, -3420), (-2300, 7900, -3420), (-2300, 6600, -3420), (2300, 6600, -3420)], s['board2'], lit=False, colour=1.2)
    fire = t.model('testfire', light=False)
    fire.move(deck)
    for a in ((1, 0, 0), (0, 0, 1)):
        a = V(*a)
        fire.face([a * -1300 + V(0, 1500, 0), a * 1300 + V(0, 1500, 0), a * 2600 - V(0, 4200, 0), a * -2600 - V(0, 4200, 0)], s['flameblue'], both=True, glow=True, colour=1.8)
        fire.face([a * -5000 + V(0, 3600, 0), a * 5000 + V(0, 3600, 0), a * 5000 - V(0, 3600, 0), a * -5000 - V(0, 3600, 0)], s['haloblue'], both=True, glow=True, colour=1.1)
    t.motion.blink(fire, 260, 90)

    # ---- the way home: supply ships at anchor, tracking dishes, the pits' garages ----
    def ship(name, at, heading, load):
        m = t.model(name)
        m.move(at, heading)
        w, l, h = 2100, 8200, 1900
        for x in (-1, 1):
            side = [(x * w, h, l), (x * w, h, -l), (x * w * .8, -400, -l), (x * w * .8, -400, l * .92)]
            m.tiled(side if x < 0 else [side[1], side[0], side[3], side[2]], s['hull'], 2 * l, h, 3000, (1.3, .62, .4))
            bow = [(0, h + 700, l + 3800), (x * w, h, l), (x * w * .8, -400, l * .92), (0, -400, l + 2400)]
            m.face(bow if x < 0 else [bow[1], bow[0], bow[3], bow[2]], s['hull'], None, (1.3, .62, .4))
        m.face([(-w, h, -l), (w, h, -l), (w * .8, -400, -l), (-w * .8, -400, -l)][::-1], s['hull'], None, (1.3, .62, .4))
        m.face([(-w, h, l), (w, h, l), (w, h, -l), (-w, h, -l)], s['hull'], None, .8)
        m.face([(0, h + 700, l + 3800), (w, h, l), (-w, h, l)], s['hull'], None, .8)
        m.box(-1700, 1700, h, h + 4300, -l + 500, -l + 3300, s['block'], tile=(3400, 2150), top=s['white'], sides='lrfbt')
        m.box(-2300, 2300, h + 4300, h + 5000, -l + 700, -l + 2600, s['lamps'], tile=(2300, 700), top=s['white'], sides='lrfbt')
        m.box(-700, 700, h + 5000, h + 6900, -l + 900, -l + 2000, s['white'], tile=2000, colour=ORANGE_LIGHT)
        if load == 'crates':
            rng = np.random.default_rng(len(name))
            for i in range(5):
                for j in range(2):
                    for k in range(rng.integers(1, 4)):
                        c = (rgb('#e8641e'), rgb('#d8d4c8'), rgb('#3a5a9a'), rgb('#c8a030'))[rng.integers(0, 4)] * 1.5
                        m.box(-1650 + j * 1700, -50 + j * 1700, h + k * 900, h + 860 + k * 900, -3600 + i * 2300, -1600 + i * 2300, s['crate'], tile=(2000, 860), colour=c)
        else:       # a nose cone and a ring of engines on the deck
            m.move(V(*at) + V(0, h + 1400, 0), heading, pitch=90)
            m.lathe([(1300, -4200), (1300, 1600), (1080, 3600), (620, 5400), (0, 6600)], 10, s['steel'], 1.0, around=2)
    ORANGE_LIGHT = rgb(ORANGE) * 1.6
    for name, p, side, turn, load in (('ship1', 'back+3000', -13500, 25, 'crates'), ('ship2', 'trough+6000', 15000, -30, 'nose'), ('ship3', 'rise+6000', -16000, 35, 'crates')):
        at, x, y, z = f(p, side)
        ship(name, V(at[0], SEA, at[2]), place.heading(road, p) + turn, load)
    for k, (p, side) in enumerate((('back+14000', 11500), ('back+19500', 15500), ('swell+9000', 12500))):
        at, x, y, z = f(p, side)
        m, deck = barge('dishes%d' % k, at[0], at[2], 2600, 2600, 3400, 30)
        m = t.model('dish%d' % k, pivot=deck + V(0, 3000, 0))
        m.move(deck)
        m.lathe([(700, 0), (420, 2400)], 8, s['steel'], 1.0, around=1)
        m.move(deck + V(0, 3000, 0), 40 * k, pitch=38)
        m.lathe([(2700, 1500), (1900, 700), (900, 150), (0, 0)], 12, s['white'], 1.1, around=2, both=True)
        strut(m, (0, 0, 0), (0, 2100, 0), 160, s['hull'])
        m.lathe([(0, 2500), (260, 2100)][::-1], 6, s['hazard'], 1.0)
        t.motion.spin(m, 'y', 900)
    m = t.model('garages')
    for k in range(6):
        at, x, y, z = place.frame(road, None, s=road.s('line-26000') + k * 2700)
        m.frame(at + x * -7900 - y * 700, x, y, z)
        m.box(-3600, 0, -900, 3300, -1300, 1300, s['hull'], tile=2600, top=s['white'], sides='lrfbt')
        m.face([(20, 2500, -1100), (20, 2500, 1100), (20, 0, 1100), (20, 0, -1100)], None, None, (1.0, .72, .38), lit=False)
        m.face([(30, 3250, -1250), (30, 3250, 1250), (30, 2560, 1250), (30, 2560, -1250)], s[('board1', 'board2', 'board3', 'board4')[k % 4]], lit=False, colour=1.2)

    # ---- a flock, and lamps on the masts ----
    for k in range(3):
        m = t.model('gulls%d' % k, light=False, pivot=(0, 0, 0))
        rng = np.random.default_rng(k)
        m.move((0, 0, 0))
        for _ in range(7):
            x, y, z = rng.normal(0, 1500), rng.normal(0, 500), rng.normal(0, 1500)
            m.face([(x - 260, y + 60, z + 160), (x + 260, y + 60, z + 160), (x + 260, y + 60, z - 160), (x - 260, y + 60, z - 160)], s['gull'], both=True)
        c = road.point(road.s(('barge', 'top', 'turn')[k]), 5000 - 9000 * (k % 2), 5200)
        turns = 24
        t.motion.keys(m, [(i * 45, c + V(math.sin(i / turns * 2 * math.pi) * 14000, 900 * math.sin(i / 4 * math.pi), math.cos(i / turns * 2 * math.pi) * 14000),
                           (90 + i / turns * 360, 0, 12)) for i in range(turns + 1)])
    return t
