"""Hekla. Cross the steam field, chase the pipes uphill and jump the
fissure. The power station comes back into view on the descent."""
import numpy as np
from kit import place, V
from kit.paint import noise, halo, mix, rgb
from ._race import Stage


def make():
    s = Stage(3)
    t = s.t
    basalt, lava, steel, soot = [s.tex(i) for i in (12, 13, 2, 1)]
    steam = t.texture('steam', halo(64, 'd6dad9', power=1.56, core=.01) *
                      noise(64, 64, 21, 7, 4, (1, 2))[:, :, None]*.79, kind='glow')
    ash = t.texture('ash', mix(rgb('171923'), '6d645e', noise(64, 64, 13, 84)))
    place.ground(t, 'flow', lambda x, z: -8000, lambda x, z: lava if z > 80000 else ash, cell=11900,
                 around=22000, light=False)
    s.deck(soot, 1010)

    # Asymmetrical rock cuts. Leave the view to the volcano clear at the
    # summit and break the outer wall as the ship picks up downhill speed.
    for a, b, side, high in [(1, 5.3, -1, 7300), (1.5, 4.8, 1, 3300), (5.9, 9.7, 1, 11000),
                              (6.5, 8, -1, 3250), (9.3, 12.85, -1, 4100), (10.1, 13, 1, 2800),
                              (14, 16.6, -1, 7500), (15, 18.4, 1, 4300), (17.6, 21.3, -1, 10500),
                              (20.2, 24.6, 1, 9400), (22.5, 23.8, -1, 1700), (25, 26.04, -1, 4200)]:
        def ledges(d, j):
            x = s.rng.uniform(3270, 5460)
            h = high*(.78+.36*np.sin(j*.66)+s.rng.uniform(-.23, .27))
            return [(2130, -1500), (x, -600), (x+610, h*.7), (x+1960, h), (x+11020, h*.45)]
        place.sweep(t, 'cut%d' % len(t.models), a, b, side, ledges, [ash, basalt, basalt, ash],
                    step=4120, most=15000, both=True, colour=1.31)
        for at in s.row(a, b, 6080):
            m = s.model(at, side*7200, radius=2210)
            if m:
                h = high*s.rng.uniform(.7, 1.76)
                m.lathe([(3270, -15600), (2800, h*.64), (1860, h), (0, h+710)], 6, basalt, around=3)
    # The insulated pressure lines follow the climbing road. The expansion
    # loops carry them to the opposite bank ahead of the small-radius bends.
    for a, b, side in [(26, 1.5, 1), (1.5, 4.45, -1), (6.62, 9.25, -1),
                       (14.48, 16.26, 1), (18.6, 20.4, 1), (23, 25.54, -1)]:
        def pipe(d, j):
            return [(3150+505*np.cos(phi), 820+505*np.sin(phi)) for phi in np.linspace(0, np.pi*2, 9)]
        place.sweep(t, 'line%d' % len(t.models), a, b, side, pipe, steel, step=2860, most=0, both=True)
        for at in s.row(a, b, 6020):
            m = s.model(at, side*3150)
            m.box(-420, 420, -6300, 710, -270, 270, soot)
            m.tube([(0, 820, -164), (0, 820, 164)], 634, 8, soot)
        m = s.model(b)
        m.tube([(side*3150, 780, 0), (side*3150, 3920, 0), (side*2320, 4750, 0),
                (-side*2320, 4750, 0), (-side*3150, 3920, 0), (-side*3150, -5600, 0)],
               518, 8, steel, around=4)
        s.shade(b)
    for at, side in [(27, 1), (.6, -1), (2, 1), (8, -1), (24, -1), (25.6, 1), (26.6, 1)]:
        m = s.model(at, side*11200, radius=5400)
        if m:
            m.lathe([(4940, -18500), (4730, 900), (3950, 2880), (2120, 6130),
                     (2370, 9020), (2570, 9210), (2120, 9210)], 12, [soot, steel, steel, steel, soot, soot], around=6)
            for x in (-2410, 2410):
                bands = [-6400, 9840, 10790, 11750, 12700, 13470]
                for i,(y,end) in enumerate(zip(bands,bands[1:])):
                    m.tube([(x,y,4180), (x,end,4180)], 737, 8, None if i%2 else soot,
                           colour=(.73,.21,.12) if i%2 else 1, around=4)
    # Hot rock is close to the track only along the faults. Each column of
    # steam rises on its own period and is blown across the field.
    for a, b, side in [(3, 4.4, 1), (9.8, 11.4, -1), (12.78, 14.4, 1), (12.93, 14.24, -1),
                       (16.2, 18, -1), (22.8, 24.2, -1)]:
        place.sweep(t, 'rift%d' % len(t.models), a, b, side,
                    lambda d, j: [(1900, -1130), (7400, -1650), (10400, 1680+1230*np.cos(j))],
                    lava, step=4530, both=True, light=False)
        for j, at in enumerate(s.row(a, b, 8080)):
            if 12.8 < at < 14.3 and j % 3 != 0:
                continue
            m = s.model(at, 5240*side, 1300, moving=True)
            t.light.lamp(m.to((-side*2520, 1520, 0)), (3.2, .52, .12), 9680)
            m.name = 'Vent%d' % len(t.models)
            for y, r in [(0, 3700), (3720, 5920)]:
                m.face([(-r, y+r, 0), (r, y+r, 0), (r, y-r, 0), (-r, y-r, 0)], steam, glow=True, both=True, lit=False)
            t.motion.keys(m, [(0, m.place), (115, m.place+V(1820*side, 2670, 470)), (207, m.place)], phase=j*53)
    for side in (-1, 1):
        s.beacons(13, 13.3, 3800, 1720, side)
        s.beacons(13.51, 13.95, 4500, 2390, side, 'ffefe3')
    # Two short fans of incandescent ejecta, clear of the landing strip.
    # Parabolic flight, with a darker crust on top and a hot broken edge.
    for at, side, cue in [(13.26, -1, 12.67), (13.77, 1, 13.19)]:
        for i in range(9):
            m = s.model(at, side*5100, -2300, moving=True)
            m.name = 'Ejecta%d' % len(t.models)
            r = s.rng.uniform(74, 288)
            m.lathe([(0,-r*1.6), (r,0), (0,r*.92)], 5, [lava, basalt], lit=False, colour=[1.73, 1.1])
            duration = 53 + i*3
            h, x, z = s.rng.uniform(4200, 9700), s.rng.uniform(-1560, 4520), s.rng.uniform(-3150, 4800)
            arc = [(i*3+round(u*duration), m.to((u*x*side, 4*h*u*(1-u), u*z)), (u*260, u*490, 0))
                   for u in np.linspace(0, 1, 9)]
            t.motion.keys(m, arc, trigger=cue)
    # A fissure opens across the jump. Keep the crossing part of each
    # trajectory high and put both ends down in the lava, off the deck.
    ember = t.texture('ember', halo(32, 'ff5f13', power=2.3), kind='glow')
    for i in range(12):
        side = (-1,1)[i%2]
        m = s.model(13.69,side*10200,-2850,moving=True)
        m.name = 'Firefall%d' % (i+1)
        r = s.rng.uniform(240,610)
        m.lathe([(0,-r),(r,0),(.76*r,.66*r),(0,r)],6,[lava,lava,basalt],lit=False,colour=[1.8,1.15,.94])
        for sign in (-1,1):
            m.face([(sign*r*3,3*r,0),(0,3*r,sign*r*3),(0,-3*r,sign*r*3),(sign*r*3,-3*r,0)],
                   ember,lit=False,both=True,glow=True)
        h = s.rng.uniform(8700,13500)
        z = s.rng.uniform(-5100,7100)
        arc = [(i*2+round(u*(81+i)),m.to((-side*20600*u,4*h*u*(1-u),z*u)),(u*430,u*290,0))
               for u in np.linspace(0,1,13)]
        t.motion.keys(m,arc,trigger=12.58,lap=2)
    t.opening_view = (152, 146, 8400)
    return t
