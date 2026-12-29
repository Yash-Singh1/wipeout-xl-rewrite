"""Karman Line. In sunlight the station is white foil and copper. Across
the terminator it is a row of black silhouettes against the ocean."""
import numpy as np
from kit import sky, V, unit, strut
from kit.paint import noise, mix, rgb
from ._race import Stage


def orbit(t):
    # Intersect each cube-map ray with a sphere. The track plane is pitched
    # to the local horizontal so the horizon swings up during the overpass.
    down = unit(V(.32, -.75, -.59))
    sun = unit(V(-.8, .28, -.56))
    terrain = noise(1024, 1024, 166, 39, 7)
    vapour = noise(1024, 1024, 54, 101, 6, stretch=(2.8, 1))
    rng = np.random.default_rng(100)
    def sample(field, u, v):
        return field[np.int32(v) % 1024, np.int32(u) % 1024]

    def paint(d):
        h = d @ down - .338
        c = np.zeros_like(d)
        stars = rng.random(h.shape)
        c[stars > .998] = rng.uniform(.12, .49, (np.sum(stars > .998), 1))
        q = np.maximum(h+.338, .338)
        normal = (d * (q - np.sqrt(np.maximum(0, q*q-.338**2)))[..., None] - down)/.941
        x, y, z = normal.transpose(2, 0, 1)
        u, v = 4390*x + 1850*z, 5070*y - 1520*z
        continents = sample(terrain, u, v)
        cloud = sample(vapour, u + 90*continents, v + 130*continents + 81*np.sin(x*33))
        cloud = cloud*.77 + sample(vapour, 3*u, 3*v)*.23
        sea = mix(rgb('092851'), '1863a2', np.clip(continents*1.65-.44, 0, 1))
        surface = mix(sea, '68785f', np.clip((continents-.725)*24, 0, 1))
        surface = mix(surface, 'f2f7ff', np.clip((cloud-.475)*6.3, 0, 1))
        day = np.clip((normal @ sun + .21)*2.4, .055, 1)
        surface *= day[..., None]
        surface[(day < .2) & (continents > .72) & (stars > .94)] = rgb('d59945')
        edge = np.exp(-np.maximum(h, 0)*20)
        surface = mix(surface, '689fd4', edge*.76)
        c = np.where((h > 0)[..., None], surface, c)
        return c + np.exp(-np.abs(h[..., None]) * 95)*[.39, .65, .97]

    sky.around(t, paint, cells=4, fine=lambda d: np.min(abs(d @ down-.338)) < .075)


def make():
    s = Stage(0)
    t = s.t
    orbit(t)
    foil, hatch, steel, copper = [s.tex(i) for i in range(4)]
    s.deck(0, 'over+1700', hatch, 740)
    s.deck('over+8000', 0, hatch, 740)
    # Pressurised pit modules share a docking collar with each tanker.
    for a, b, side in [(24.7, 1.3, -1), (4, 6.65, 1), (9, 10.3, -1), (20.4, 22.5, 1)]:
        for j, at in enumerate(s.row(a, b, 9300)):
            m = s.model(at, 6150*side, 700, 2010)
            if m:
                m.tube([(0, 0, -4700), (0, 0, -3600), (0, 0, 3600), (0, 0, 4700)],
                       [970, 2020, 2020, 970], 10, foil if j % 3 else steel, around=4, ends=True)
                m.tube([(0, 0, -4320), (0, 0, -3720)], 1660, 10, hatch, around=5)
                m.box(-610, 610, 1810, 2440, -1180, 1180, hatch)
                m.box(-4350, 4350, -2040, -1290, -490, 490, steel)
    # Starships. A dark tiled belly, bright steel spine, swept control flaps
    # and a cluster of recessed bells. The second ship drifts into its berth.
    for j, (at, x, h, angle) in enumerate([(.42, 11200, 3800, 63), (5.63, -15600, 2900, -72),
                                           (15.5, 12400, 3900, 18), (22.8, -11500, 1000, -50)]):
        m = s.model(at, x, h, moving=True)
        p = m.place
        m.move(p, 20+j*45, pitch=angle)
        profile = [(1600, -9300), (1630, 3100), (1580, 5400), (1230, 7350), (690, 8840), (120, 9670), (0, 9690)]
        m.lathe(profile, 8, steel, around=4, sweep=210, start=-105)
        m.lathe(profile, 6, hatch, colour=.46, around=3, sweep=150, start=105)
        for k in (-1, 1):
            for y, reach, height in [(-9000, 3550, 5300), (4460, 2390, 3030)]:
                m.face([(k*1100, y, 0), (k*reach, y, 0), (k*reach, y+height*.32, 0),
                        (k*1170, y+height, 0)], steel, both=True)
        for dx, dz in [(-700, 0), (700, 0), (0, 760), (0, -760)]:
            m.tube([(dx, -9900, dz), (dx, -9020, dz)], [462, 340], 6, hatch, ends=True)
        if j == 1:
            t.motion.keys(m, [(0, p), (240, p+V(0, 4800, 9500)), (480, p)])
    # A solar farm with each pair of paddles hinged off the same axle.
    for a, b, side in [(1.65, 4, -1), (8.45, 10, 1), (11.25, 14.8, -1), (16.9, 17.94, 1), (23.1, 24.7, 1)]:
        for k, at in enumerate(s.row(a, b, 12600)):
            m = s.model(at, side*8400, 1450, 3520)
            if m is None:
                continue
            m.box(-600, 600, -1230, 720, -720, 720, foil)
            m.box(-380, 380, -420, 210, -6300, 6300, hatch)
            for sign in (-1, 1):
                for j in range(3):
                    y = sign*(850+4320*j)
                    z = y+sign*4280
                    dx, ex = y*side*.32, z*side*.32
                    for i in (-1, 1):
                        m.face([(ex, z, i*215), (ex, z, i*4700), (dx, y, i*4700), (dx, y, i*215)],
                               copper, colour=(1.24, 1.16, 1) if sign == 1 else (.65, .67, .85), both=True, lit=False)
                strut(m, (0, 0, 0), (side*sign*4500, sign*14000, 0), 230, steel)
            s.shade(at, .49, 2)
    # Radiator trusses break up the black part of the sky. The short
    # wing sits on the inner bank so the distant crossing stays visible.
    for a, b, side in [(1.08, 2.33, 1), (8.63, 9.87, -1), (13.8, 16.62, 1), (19.9, 20.72, -1)]:
        for j, at in enumerate(s.row(a, b, 8550)):
            m = s.model(at, side*5200, radius=2580)
            if not m:
                continue
            m.box(-730, 730, -1690, 1830, -2930, 2930, hatch)
            m.box(-560, 560, 1830, 2310, -3080, 3080, foil)
            for z in (-2000, 0, 2000):
                strut(m, (0, 0, z), (side*5100, 8630, z), (380, 1700), steel, tile=2300)
            strut(m, (-side*2300, -830, 0), (side*6760, 6180, 0), 430, foil)
            if j % 2:
                m.tube([(0, -1360, 0), (-side*5340, -1360, 0)], 518, 8, foil)
            t.light.lamp(m.to((-side*1380, 1320, 0)), (1.23, .6, .23), 7030)
    # The approach to the jump runs through the bearing of a rotating habitat.
    for n, at in enumerate([6.55, 10.85, 16.8, 17.45, 19.6, 23.1]):
        m = s.model(at, 0, 1620, moving=True)
        radius = 8200 if n == 3 else 5330
        for j in range(16):
            a, b = np.pi*j/8, np.pi*(j+1)/8
            p, q = [V(radius*np.cos(u), radius*np.sin(u), 0) for u in (a, b)]
            strut(m, p, q, 1290, foil if j % 4 else hatch)
            if j % 4 == 0:
                strut(m, p*.95, p*1.45, 700, steel)
        if n == 3:
            t.motion.spin(m, 'z', 730)
        s.shade(at)
    s.beacons(17, 18, 4800, 1320, -1, 'fff0bf')
    s.beacons(17, 18, 4800, 1320, 1, 'fff0bf')
    return t
