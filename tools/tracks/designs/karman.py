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
    s.deck(hatch, 740)
    # Pressurised pit modules share a docking collar with each tanker.
    for a, b, side in [(24.7, 1.3, -1), (4, 5.13, 1), (20.4, 21.32, 1)]:
        for j, at in enumerate(s.row(a, b, 9300)):
            m = s.model(at, 6150*side, 700, 2010)
            if m:
                m.tube([(0, 0, -4700), (0, 0, -3600), (0, 0, 3600), (0, 0, 4700)],
                       [970, 2020, 2020, 970], 10, foil if j % 3 else steel, around=4, ends=True)
                m.tube([(0, 0, -4320), (0, 0, -3720)], 1660, 10, hatch, around=5)
                m.box(-610, 610, 1810, 2440, -1180, 1180, hatch)
                m.box(-4350, 4350, -2040, -1290, -490, 490, steel)
    # The two materials meet on shared meridians. Continue the skirt
    # across the engine bay to a solid thrust plate behind the nozzles.
    for j, (at, x, h, angle) in enumerate([(.42, 11200, 3800, 63), (5.63, -15600, 2900, -72),
                                           (15.5, 12400, 3900, 18), (4.74, 0, 5790, -84)]):
        m = s.model(at, x, h, moving=True)
        p = m.place
        m.move(p, 0 if j == 3 else 20+j*45, pitch=angle)
        profile = [(1630, -9300), (1630, -4300), (1630, 0), (1630, 3100), (1580, 5400),
                   (1230, 7350), (690, 8840), (0, 9700)]
        m.lathe(profile, 10, foil, around=5, sweep=225, start=-112.5, both=True, colour=1.35)
        m.lathe(profile, 6, hatch, around=3, sweep=135, start=112.5, both=True, colour=.59)
        m.lathe([(0, -9070), (1470, -9070), (1490, -9300), (1630, -9300)], 16,
                [steel, hatch, foil], around=8, both=True)
        m.lathe([(1640, -7400), (1640, -7170)], 16, steel, around=8)
        for k in (-1, 1):
            for y, reach, height, root in [(-9000, 3550, 5300, 1440), (4460, 2390, 3030, 940)]:
                outline = [(k*root, y), (k*reach, y), (k*reach, y+height*.32), (k*root, y+height)]
                for z in (-150, 150):
                    m.face([(x, h, z) for x, h in outline], foil if z > 0 else hatch, both=True)
                for a, b in zip(outline, outline[1:]):
                    m.face([(*a, -150), (*a, 150), (*b, 150), (*b, -150)], steel, both=True)
        for k in range(6):
            a = k*np.pi/3
            offset, radius = (1030, 434) if k % 2 else (544, 305)
            x, z = offset*np.cos(a), offset*np.sin(a)
            m.tube([(x, -9810, z), (x, -9250, z), (x, -8970, z)], [radius, 244, 300],
                   8, steel, both=True)
            m.tube([(x, -9820, z), (x, -9740, z)], radius*.94, 8, hatch, ends=True, colour=.27)
        if j == 3:
            # On the first straight the ship passes directly over the
            # pit lane. Keep it climbing as it clears the far bend.
            t.motion.keys(m, [(0, p+V(0, 3200, -33400)), (44, p), (103, p+V(0, 20400, 48900))],
                          trigger=3.79)
        if j == 1:
            t.motion.keys(m, [(0, p), (240, p+V(0, 4800, 9500)), (480, p)])
    # Look through the missing wall of the dock into the payload bay.
    for at, hand in [(7.21, -1), (7.67, 1)]:
        m = s.model(at, 9290, 1150)
        m.tube([(0,-5750,0), (0,4490,0)], 2490, 12, foil, around=6, ends=True)
        for y in (-2180, 1270, 3660):
            m.tube([(0,y,0), (0,y+490,0)], 2610, 12, hatch, around=6)
        for z in (-1620, 1620):
            strut(m, (-4940, -3280, z), (-4600, 2230, z), 680, steel)
            strut(m, (-4600, 2230, z), (-1430, 3580, z*hand), 680, foil)
    # An entire wheel rises above the far lobe, viewed edge-on heading
    # west, then face-on through the switchback. Its axis is world Z.
    pivot = V(130000, 23700, 179000)
    m = t.model('habitat', pivot=pivot).move(pivot)
    m.tube([(0, 0, -7020), (0, 0, 6200)], 3280, 12, steel, around=6, ends=True)
    for i in range(32):
        a, b = [V(np.cos(u), np.sin(u), 0) for u in np.array([i, i+1])*np.pi/16]
        strut(m, a*16900, b*16900, 2900, foil if i % 8 else hatch, colour=1.65)
        strut(m, a*14600, b*14600, 1560, steel)
        if i % 4 == 0:
            for sign in (-1, 1):
                strut(m, a*2500+V(0,0,sign*5400), a*16800, 950, foil)
            strut(m, a*14500, a*19600, 2100, hatch)
            strut(m, a*19500, a*20400, 890, colour=(1,.44,.16), lit=False)
    t.motion.spin(m, 'z', 2180)
    # Deep-space dishes on the dark outbound leg. The feed horns and
    # three legs cast a silhouette against each broad aluminium bowl.
    for at, side, scale in [(11.82, -14600, .8), (12.94, 18000, 1.25), (14.26, 15200, .6)]:
        m = s.model(at, side, 2500, 7300*scale)
        if not m:
            continue
        m.move(m.place, 90+at*4, pitch=-59, scale=scale)
        m.lathe([(780,-5700), (1740,-2800), (1640,-1750), (620,-1230), (620,0)],
                10, [hatch, foil, steel, foil], around=5, both=True)
        m.lathe([(0,0), (3100,360), (5890,1180), (8260,2490), (8300,2820)],
                16, [steel, foil, foil, hatch], around=8, both=True, lit=False, colour=1.15)
        for a in np.arange(3)*np.pi*2/3:
            strut(m, (7500*np.sin(a), 2130, 7500*np.cos(a)), (0,7420,0), 220, steel)
        m.lathe([(0,6430), (940,6680), (710,7590), (0,7860)], 8, hatch, around=4)
    # A solar farm with each pair of paddles hinged off the same axle.
    for a, b, side in [(1.65, 4, -1), (8.45, 10, 1), (23.1, 24.7, 1)]:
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
    for a, b, side in [(1.08, 2.33, 1), (8.63, 9.87, -1), (14.91, 15.98, 1), (19.9, 20.72, -1)]:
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
    for n, at in enumerate([6.55, 17.28, 17.45, 17.62, 19.6]):
        m = s.model(at, 0, 1620, moving=True)
        radius = 5940 if 1 <= n <= 3 else 5330
        for j in range(16):
            a, b = np.pi*j/8, np.pi*(j+1)/8
            p, q = [V(radius*np.cos(u), radius*np.sin(u), 0) for u in (a, b)]
            strut(m, p, q, 1290, foil if j % 4 else hatch)
            if j % 4 == 0:
                strut(m, p*.95, p*1.45, 700, steel)
        if 1 <= n <= 3:
            # Counter-rotating collars frame the horizon through the roll.
            for j in range(0, 16, 4):
                a = np.pi*j/8
                u = V(np.cos(a), np.sin(a), 0)
                strut(m, u*4460, u*5640, 490, colour=(1, .45, .14), lit=False)
            t.motion.spin(m, 'z', 505 if n == 2 else -655)
        s.shade(at)
    s.beacons(17, 18, 4800, 1320, -1, 'fff0bf')
    s.beacons(17, 18, 4800, 1320, 1, 'fff0bf')
    return t
