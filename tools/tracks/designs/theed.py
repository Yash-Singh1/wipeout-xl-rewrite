"""Theed Falls. The racing line traces the course of the spillway
from the gardens to the river floor, then follows the viaduct home."""
import numpy as np
from kit import place
from kit.paint import halo, mix, noise, rgb
from ._race import Stage


def make():
    s = Stage(1)
    t = s.t
    arcade, copper, cliff, trees = [s.tex(i) for i in range(4, 8)]
    limestone = s.tex(10)
    water = t.texture('water', mix(rgb('1c4946'), '589194', noise(64, 64, 9, 12, stretch=(4, .6))))
    streams = noise(64, 128, 8, 72, 4, (.42, 4))
    falls = t.texture('falls', mix(rgb('477679'), 'effffc', streams**.7))
    mist = t.texture('mist', halo(64, 'caeeef', power=1.2, core=.04) *
                     noise(64, 64, 15, 19, 5)[:, :, None]*.64, kind='glow')
    place.ground(t, 'river', lambda x, z: -10100, water, cell=10600, around=25000, light=False)
    s.deck(0, 0, limestone, 1250, colour=(1.4, 1.31, .97))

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
            m = s.model(at, side*5000, radius=2240)
            if m:
                m.box(-1720, 1720, -16300, -600, -3100, 3100, cliff)
                m.box(-1770, 1770, -600, 3100, -3040, 3040, arcade, colour=1.17)
                m.box(-1920, 1920, 3100, 3570, -3190, 3190, limestone, colour=1.63)
                m.box(-1850, 1850, 3570, 4950, -3050, 3050, copper, taper=.34)
    # Broken escarpments across the valley. Water is lit by the sky even
    # where the cliff is in shadow. Thin ribbons of spray break up the foot.
    for a, b, side in [(2.1, 4.7, 1), (5.8, 10.35, -1), (8.75, 12.3, 1),
                       (11.1, 16.1, -1), (16.7, 18.9, 1), (19, 21, -1)]:
        def bank(d, j):
            h = 9400+3200*np.cos(j*.64)+950*np.sin(j*3)
            x = 6600+1550*np.cos(j*.9)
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
            if j % 6 in (0, 1, 2):
                h = 8900+1200*np.cos(j)
                m.face([(0, h, -3130), (0, h, 3130), (-side*890, -18200, 3130),
                        (-side*890, -18200, -3130)], falls, colour=[1.3, 1.3, .55, .55], both=True, lit=False, split=5000)
                m.box(-570, 570, h-130, h+160, -3130, 3130, water)
                m.box(min(side*240, side*2680), max(side*240, side*2680),
                      -18400, h-110, -3110, 3110, cliff, tile=6500, top=trees)
                if j % 6 == 1:
                    spray = s.model(at, side*3610, -1110, moving=True)
                    for dx, dz, size in [(0, 0, 4380), (-side*1250, 1490, 3170), (0, -2810, 3920)]:
                        spray.face([(dx-size, size, dz), (dx+size, size, dz),
                                    (dx+size, -size, dz), (dx-size, -size, dz)], mist,
                                   lit=False, glow=True, both=True)
                    t.motion.keys(spray, [(0, spray.place), (63, spray.to((-side*890, 1840, 1210))),
                                          (141, spray.place)], phase=j*32)
            else:
                p = m.place
                for dz in (-1380, 1370):
                    m.place = p + m.matrix[:, 2]*dz
                    m.lathe([(760, -6000), (1130, 1200), (840, 4000), (0, 6540+dz)], 6, trees, around=3)
    # Aqueduct across the river, with columns separating the two playable routes.
    for at in s.row(5.39, 5.69, 6400):
        m = s.model(at, -4230, -1800)
        m.box(-930, 930, -22400, 11300, -930, 930, arcade, tile=5300)
        m.box(-1260, 1260, 9750, 11090, -1220, 1220, limestone, colour=1.7)
        m.lathe([(1060, 11300), (890, 12100), (0, 12900)], 8, copper)
    for a, b in [(22.81, .5), (3.47, 4.6), (10.4, 11.5), (14.74, 15.54), (19.1, 19.81)]:
        for at in s.row(a, b, 6600):
            m = s.model(at)
            for side in (-1, 1):
                x = side*3340
                m.box(x-540, x+540, -13900, 3470, -700, 700, limestone, colour=1.68)
                m.box(x-790, x+790, 3350, 3820, -810, 810, copper)
            m.tube([(0, 2840, -720), (0, 2840, 720)], 2790, 10, limestone,
                   start=-90, sweep=180, inside=True, both=True)
            for sign in (-1, 1):
                for j in range(8):
                    a, b = (j-4)*.7, (j-3)*.7
                    p = lambda x: (x*1000, 2800+1000*np.sqrt(max(0, 7.84-x*x)), sign*720)
                    m.face([(a*1000, 6720, sign*720), (b*1000, 6720, sign*720), p(b), p(a)],
                           limestone, both=True, colour=1.52)
            m.box(-3980, 3980, 6710, 7880, -960, 960, arcade)
            s.shade(at, .5)
    # Copper-winged river ferries pass over the falls, clear of both lanes.
    for i, at in enumerate([5.6, 9.5, 16.35]):
        m = s.model(at, 0, 4840, moving=True)
        m.tube([(0, 0, -1540), (0, 0, 220), (0, 0, 2370)], [290, 500, 0], 6, copper)
        for side in (-1, 1):
            m.face([(0, 0, 1360), (side*3000, 140, -990), (0, 0, -780)], copper, both=True, colour=1.55)
        d = m.matrix[:, 0]*16900
        t.motion.keys(m, [(0, m.place-d), (85, m.place+d), (86, m.place+d, None, False), (145, m.place-d)], smooth=False)
    return t
