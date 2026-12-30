"""Theed Falls. The racing line traces the course of the spillway
from the gardens to the river floor, then follows the viaduct home."""
import numpy as np
from kit import place, strut
from kit.paint import mix, noise, rgb
from ._race import Stage


def make():
    s = Stage(1)
    t = s.t
    arcade, copper, cliff, trees = [s.tex(i) for i in range(4, 8)]
    limestone = s.tex(10)
    water = t.texture('water', mix(rgb('1c4946'), '589194', noise(64, 64, 9, 12, stretch=(4, .6))))
    streams = noise(64, 128, 8, 72, 4, (.42, 4))
    falls = t.texture('falls', mix(rgb('477679'), 'effffc', streams**.7))
    droplets = noise(32, 32, 5, 19, 3, stretch=(.65, 1.8))
    broken = np.maximum(0, droplets-.36)*np.sin(np.linspace(0, np.pi, 32))[:, None]
    foam = t.texture('foam', broken[..., None]*rgb('d7fffa')*1.7, kind='glow')
    place.ground(t, 'river', lambda x, z: -10100, water, cell=10600, around=25000, light=False)
    s.deck(limestone, 1250, colour=(1.4, 1.31, .97))

    def palace(at, side, size, high):
        m = s.model(at, side, high, size+500)
        if m is None:
            return
        m.lathe([(size*1.16, -31000), (size*1.16, -5890), (size, -5420), (size, -780),
                 (size*1.09, -600), (size*1.09, 0), (size*.91, 0)], 10,
                [cliff, limestone, arcade, limestone, limestone, copper],
                colour=[.94, 1.55, 1.2, 1.6, 1.6, 1], around=5)
        m.lathe([(size*.92, 0), (size*.89, size*.4), (size*.67, size*.81),
                 (size*.24, size*1.09), (size*.13, size*1.12), (size*.13, size*1.36),
                 (0, size*1.9)], 10, copper, around=5, colour=(1, 1.4, 1.3))

    # The outer bank is built up to the upper city. The inside has
    # gaps between the domes through which the next terrace can be seen.
    for a, b, side in [(21, 2, 1), (1, 5, -1), (5.8, 7, 1), (15.7, 19, -1), (18.7, 21, 1)]:
        for j, at in enumerate(s.row(a, b, 10500)):
            palace(at, side*(9700 if j % 3 else 15500), [3180, 2310, 4080][j % 3],
                   [5200, 7230, 10400, 3200][j % 4])
        for at in s.row(a, b, 6400):
            if 1.9 < at < 3.45 or 16 < at < 17.7:
                continue
            m = s.model(at, side*5000, radius=2240)
            if m:
                m.box(-1720, 1720, -16300, -600, -3100, 3100, cliff)
                m.box(-1770, 1770, -600, 3100, -3040, 3040, arcade, colour=1.17)
                m.box(-1920, 1920, 3100, 3570, -3190, 3190, limestone, colour=1.63)
                m.box(-1850, 1850, 3570, 4950, -3050, 3050, copper, taper=.34)
    # Broken escarpments across the valley. Water is lit by the sky even
    # where the cliff is in shadow. Thin ribbons of spray break up the foot.
    for a, b, side in [(2.1, 4.7, 1), (6.15, 7.3, -1), (8.75, 12.3, 1),
                       (11.1, 12.65, -1), (14.48, 15.2, -1), (16.7, 18.9, 1), (19, 21, -1)]:
        def bank(d, j):
            h = 9400+3200*np.cos(j*.64)+950*np.sin(j*3)
            x = 7300+2080*np.cos(j*.9)+1350*np.sin(j*.39)
            return [(x-1500, -19000), (x, h*.16), (x+600, h), (x+3400, h+1350),
                    (x+6240, h+260), (x+6940, -19000)]
        # Seen end-on from the aqueduct, each ridge needs a solid
        # cross-section all the way down to the river.
        distances = place.steps(s.r, a, b, 4370)
        for j in (0, len(distances)-1):
            d = distances[j]
            m = s.model(s.r.place(d))
            profile = bank(d, j)
            edge = s.clear.reach(d, side, profile[0][0], 15800, 2500)
            foot, centre, top, crest, back, end = [(side*min(x, edge), y, 0) for x, y in profile]
            m.face([top, crest, back], trees, both=True)
            m.face([top, back, end, foot], cliff, both=True, split=4400)
            m.face([top, foot, centre], cliff, both=True)
        place.sweep(t, 'crag%d' % len(t.models), a, b, side, bank, [cliff, cliff, trees, trees, cliff],
                    step=4370, both=True, most=15800, colour=(1, 1.08, 1))
        for j, at in enumerate(s.row(a, b, 5700)):
            m = s.model(at, side*(4650+470*np.sin(j)), 0, 1200)
            if not m:
                continue
            if np.cos(at*3.5+side)+.6*np.sin(j*1.6) > .12:
                h = 8250+1840*np.cos(at*4)
                w = 2150+980*np.cos(at*8)
                m.face([(0, h, -w), (0, h, w), (-side*890, -18200, w),
                        (-side*890, -18200, -w)], falls, colour=[1.3, 1.3, .55, .55], both=True, lit=False, split=5000)
                m.box(-570, 570, h-130, h+160, -w, w, water)
                m.box(min(side*240, side*2680), max(side*240, side*2680),
                      -18400, h-110, -w-130, w+130, cliff, tile=6500, top=trees)
                # Break the sheet against a ledge at road level. Short
                # glints travel down the face, ending in a fan of foam.
                m.box(-980, 980, -3210, -990, -w-220, w+220, cliff, taper=.9, top=water)
                spray = s.model(at, side*(4650+470*np.sin(j)-970), -970, moving=True)
                spray.name = 'Spray%d' % len(t.models)
                for dz in np.linspace(-w, w, 6):
                    height = s.rng.integers(340, 1070)
                    spray.face([(-side*1550, height, dz-390), (-side*1180, height, dz+670),
                                (0, 0, dz+570), (0, 0, dz-510)], foam, lit=False, glow=True, both=True)
                    m.face([(-side*230, h, dz), (-side*230, h, dz+170),
                            (-side*810, -1060, dz+330)], colour=(.78,.92,.92), both=True, lit=False)
                t.motion.keys(spray, [(0, spray.place), (11, spray.to((-side*250, 220, 110))),
                                      (26, spray.place)], phase=j*11)
            elif j % 4 != 3:
                p = m.place
                for k,dz in enumerate(s.rng.uniform(-2370, 2370, 3)):
                    m.place = p + m.matrix[:, 2]*dz + m.matrix[:, 0]*(k-1)*390
                    h = s.rng.integers(2800, 7200)
                    m.lathe([(760, -6000), (1130, 1200), (840, h*.7), (0, h)], 6, trees, around=3)
    # The spillway is above the low line and below the eye of a pilot
    # on the aqueduct. Each stone sluice carries water out to the gorge.
    for at in (5.36, 5.48, 5.60):
        m = s.model(at)
        for x in (-4260, 4260):
            m.box(x-860, x+860, -21500, 5340, -1200, 1200, arcade, tile=4800)
            m.box(x-1180, x+1180, 3230, 4150, -1400, 1400, limestone, colour=1.6)
            strut(m, (x, 2900, 0), (x*.45, 5180, 0), (880, 2160), limestone, colour=1.6)
        m.box(-5420, 5420, 4890, 6250, -1190, 1190, limestone, tile=2700, top=water)
        m.face([(5450,6250,-1200), (5450,6250,1200), (7380,-20000,1200),
                (7380,-20000,-1200)], falls, both=True, lit=False, split=4100)
        s.shade(at, .45, 2)
    # Put the finish on the arch itself. Clear the first grid boxes
    # and keep a full bay between the banner and the preceding arch.
    arches = [*s.row(22.68, 22.94, 7900), 0, .36, *s.row(10.4, 11.5, 6600), *s.row(19.1, 19.81, 6600)]
    for at in arches:
        m = s.model(at)
        for side in (-1, 1):
            x = side*3340
            m.box(x-540, x+540, -13900, 3470, -700, 700, limestone, colour=1.68)
            m.box(x-790, x+790, 3350, 3820, -810, 810, copper)
        # Both elevations and the soffit share the same voussoir edges.
        arc = [(2800*np.sin(a), 2840+2800*np.cos(a)) for a in np.linspace(-np.pi/2, np.pi/2, 11)]
        for (x,y), (u,v) in zip(arc, arc[1:]):
            m.face([(x,y,-720), (u,v,-720), (u,v,720), (x,y,720)], limestone, both=True)
            for z in (-720,720):
                m.face([(x,6710,z), (u,6710,z), (u,v,z), (x,y,z)], limestone, both=True, colour=1.52)
        for x in (-3340,3340):
            m.box(x-540, x+540, 3820, 6710, -720, 720, limestone, sides='lrfb', colour=1.52)
        if at == 0:
            banner = s.sign('THEED', '1f534c', 'ffe7ae')
            m.box(-3980, 3980, 6710, 7880, -960, 960, arcade, sides='lrftu')
            m.face([(-3980,7880,-960), (3980,7880,-960), (3980,6710,-960), (-3980,6710,-960)],
                   banner, lit=False)
        else:
            m.box(-3980, 3980, 6710, 7880, -960, 960, arcade)
        s.shade(at, .5)
    # A single patrol above the basin. The two ferries stay in formation
    # all the way round instead of disappearing on the return trip.
    def ferry(m):
        m.tube([(0, 0, -1540), (0, 0, 220), (0, 0, 2370)], [290, 500, 0], 6, copper, ends=True)
        for side in (-1, 1):
            m.face([(0, 0, 1360), (side*3000, 140, -990), (0, 0, -780)], copper, both=True, colour=1.55)
            m.tube([(side*1730, 80, -1380), (side*1730, 80, 300)], 230, 6, limestone, ends=True)
    for i in range(2):
        m = s.model(15.84, 0, 11400+i*1280, moving=True)
        m.name = 'BasinFerry%d' % (i+1)
        ferry(m.move(m.place))
        s.circle(m, 12600+i*2450, 403, phase=43-i*23)
    # A rescue flight banks through the open sky above the waterfall.
    # The second boat peels off in the opposite direction on lap two.
    for i, side in enumerate((-1, 1)):
        m = s.model(5.59, 0, 9000, moving=True)
        m.name = 'WeirRescue%d' % (i+1)
        ferry(m)
        flight = [(0, -35500, 23200, -34000, 31), (40, -13000, 14300, -7400, 18),
                  (72, -3200, 11100, 4800, 6), (98, 0, 8860, 17000, -20),
                  (123, 14700, 14500, 28600, -42), (174, 52000, 34600, 49300, -8)]
        t.motion.keys(m, [(f,m.to((side*x-7500,y-9000,z)),(side*26,0,side*roll)) for f,x,y,z,roll in flight],
                      trigger=5.23, both_routes=True, lap=i+1)
    # A small flock lifts from the parapet as the player enters the weir.
    for j in range(7):
        m = s.model(5.63, 2710, 2760, moving=True)
        for side in (-1, 1):
            elbow = (side*220, 110, 0)
            m.face([(0,0,90), elbow, (0,0,-140)], colour=(1,.96,.85), both=True, lit=False)
            m.face([elbow, (side*420,20,-70), (0,0,-140)], colour=(.79,.87,.9), both=True, lit=False)
        m.name = 'WeirBird%d' % (j+1)
        x = 540*(j%3)
        z = j*780
        mpath = [(0, (x,0,z)), (28+j, (x-1140,1470+j*80,z+1240)),
                 (57+j, (x-4420,4280+j*330,z+6740)), (154, (x-19300,18300,z+27400))]
        t.motion.keys(m, [(f, m.to(p)) for f,p in mpath], trigger=5.23, both_routes=True)
    t.opening_view = (16, 146, 8400)
    return t
