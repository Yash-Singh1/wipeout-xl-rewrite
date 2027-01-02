"""Mojave Terminal. A 1960s spaceport on a dry lake: out past the terminal
and the boneyard, up the mesa to the launch pad, off its edge and home
through the hangars and over the gorge."""
import math
import numpy as np
from kit import strut, V
from kit.paint import canvas, glow, grain, mask, mix, noise, rgb, written
from . import _terminal as T
from ._terminal import Site, board, bulb, card, crag, hoop, material, repeat, span, tint

ORANGE, TEAL, CREAM = 'f26a1b', '1f8a8a', 'f4ecd8'


def tiles(s):
    t = s.t
    concrete = repeat(tint(material(5, 128, 64), 'a39a8c', .7, .6), 2)
    T.wall(t, 'rail', T.rail(concrete*.9, ORANGE, CREAM))
    s.skin(0, 268, low='rail')
    T.wall(t, 'guide', T.guide(concrete, 'ffb21a'))
    # Terminal mosaic, with the name on the left wall.
    mosaic = repeat(material(0, 128), 3)
    T.wall(t, 'mosaic', mosaic)
    name = mix(canvas(384, 128, TEAL), CREAM, written(384, 128, 'MOJAVE', height=70, weight=1.2, slant=.2))
    name[:10] = name[-10:] = rgb(ORANGE)
    T.wall(t, 'name', grain(name, .05))
    # Jetway.
    panels = repeat(material(6, 128), 3)
    T.wall(t, 'panels', panels)
    ceil = tint(material(6, 128), 'd8d2c4', .8)*.8
    for v in (16, 80):
        ceil[v:v+32, 28:36] = ceil[v:v+32, 92:100] = rgb('fff2cc')
    T.floor(t, 'lamps', ceil)
    frame, a = T.glazing(384, 128, 'e8e2d4', panes=4, bar=14, edge=12, accent=ORANGE)
    T.wall(t, 'glass', frame, a)
    frame, a = T.glazing(128, 128, 'e8e2d4', panes=2, bar=10, edge=8, rows=2)
    T.floor(t, 'skylight', frame, a)
    # Halls.
    T.wall(t, 'control', material(7, 128)*1.25)
    hangar = tint(material(109, 128), 'a9a59c', .9)
    hangar[70:84] = rgb(ORANGE)
    hangar[88:92] = rgb(TEAL)
    T.wall(t, 'hangar', hangar)
    truss = tint(material(111, 128), '8d8a86', .85)
    truss[52:76, 52:76] = rgb('fff0c0')
    T.floor(t, 'truss', truss)
    T.wall(t, 'rock', repeat(material(2, 128), 2))
    T.floor(t, 'rockroof', material(2, 128)*.8)
    # Runway concrete for the approach to the leap.
    y, x = np.mgrid[:256, :128]
    run = repeat(tint(material(5, 128), '7d776f', .85, .3), 1, 2)
    run = mix(run, CREAM, ((x > 118) & (y < 150)) | ((x > 8) & (x < 14)))
    run = mix(run, '20201e', np.exp(-((x-70)/14.)**2)*noise(128, 256, 20, 3, 3, (1, 4))*.7)
    T.floor(t, 'runway', run)


def jet(m, s, scale=1., livery=ORANGE, broken=False):
    """An airliner, nose along +z, standing on y=0."""
    skin = s.tex(3)
    k = scale
    P = lambda x, y, z: (x*k, y*k, z*k)
    m.tube([P(0, 1500, -5200), P(0, 1300, -3600), P(0, 1300, 3400), P(0, 1200, 4600), P(0, 1050, 5300)],
           [r*k for r in (250, 800, 800, 560, 0)], 8, skin, around=2, ends=True)
    c = rgb(livery)
    for side in (-1, 1):
        if not (broken and side > 0):
            m.face([P(side*700, 1050, 1200), P(side*5200, 1300, -1500), P(side*5200, 1300, -2200), P(side*700, 1050, -1300)],
                   s.plain, both=True)
            m.tube([P(side*2300, 700, 600), P(side*2300, 700, -700)], 380*k, 6, s.dark, ends=True)
        m.face([P(side*300, 1600, -3900), P(side*2000, 1700, -5000), P(side*2000, 1700, -5400), P(side*300, 1600, -5000)],
               s.plain, both=True)
        m.face([P(side*815, 1250, 3300), P(side*815, 1250, -3500), P(side*815, 1080, -3500), P(side*815, 1080, 3300)],
               colour=c, both=True, lit=False)
    m.face([P(0, 1900, -3300), P(0, 3900, -4900), P(0, 3900, -5600), P(0, 1700, -5100)], colour=c, both=True)


def rocket(m, s, h=26000, r=1700):
    body, dark = s.plain, s.dark
    m.lathe([(r*.8, 0), (r, h*.06), (r, h*.3), (r, h*.34), (r, h*.62), (r*.8, h*.68), (r*.8, h*.84), (r*.45, h*.93), (0, h)],
            10, [dark, body, None, body, dark, body, body, None],
            colour=[1, 1.1, rgb(ORANGE), 1.1, 1, 1.1, 1.1, rgb(ORANGE)], around=3)
    for a in range(4):
        c, d = math.cos(a*math.pi/2+.78), math.sin(a*math.pi/2+.78)
        m.face([(c*r, h*.2, d*r), (c*r*2.1, h*.04, d*r*2.1), (c*r*2.1, -h*.01, d*r*2.1), (c*r, h*.05, d*r)],
               colour=rgb(ORANGE), both=True)


def joshua(s):
    def draw(d):
        rng = np.random.default_rng(4)
        def limb(x, y, a, n, w):
            x2, y2 = x+math.sin(a)*n, y-math.cos(a)*n
            d.line([(x, y), (x2, y2)], w)
            if w < 2.2:
                for k in range(9):
                    b = k*math.pi*2/9
                    d.line([(x2, y2), (x2+6*math.cos(b), y2+6*math.sin(b))], 1.6)
                return
            for o in (-.6, .55):
                limb(x2, y2, a*.5+o+rng.uniform(-.2, .2), n*.72, w*.68)
        limb(32, 64, .05, 20, 6)
    a = mask(64, 64, draw)
    return s.t.texture('joshua', grain(canvas(64, 64, '5d5a3a'), .25), kind='cut', alpha=a)


def make():
    s = Site(0, plates=3, drift='c9a878')
    t, rng = s.t, s.rng
    T.horizon(t, 0, -16, 30, roll=200, below='b98a5c')
    tiles(s)
    sand, rock, facade = s.tex(4, 96), s.tex(2, 96), s.tex(1)
    concrete = t.texture('concrete', tint(material(5), 'a59c90', .6, .55))
    s.plain = t.texture('plain', tint(material(102), 'e4e0d6', .8, .7))
    s.dark = t.texture('dark', tint(material(101), '55504c', .8))
    white = t.texture('stucco', tint(material(5), 'efe6d2', .9, .5))
    tree = joshua(s)
    lamp = s.glow('lamp', 'ffb45a')
    red = s.glow('red', 'ff3020', 2.1, (10, '1-000'))
    solar = t.texture('solar', tint(material(103), '2c4a8a', .9, 1.4))

    apron = lambda x, z: concrete if (x > -8000 and -200000 < z < -95000) or (-45000 < x < -12000 and 10000 < z < 170000) else sand
    s.terrain(apron, rock, colour=(1.05, 1, .95), skirt=sand)
    s.deck(concrete, 800, piers=concrete, every=2)

    # ---- terminal and apron ----
    # Hoardings along the grid carry the name.
    for i in span(262, 9)[1::3]:
        s.skin(i, i, high='name', sides=(-1,))
        s.skin(i, i, high='mosaic', sides=(1,))
        for side in (-1, 1):
            s.hoarding(i, side, white)
    start = s.sign('TERMINAL 4', TEAL, CREAM)
    s.gate(T.START, white, start, lamp=lamp)
    # The terminal: a long glazed hall under a folded roof.
    m = s.world((41500, -600, -140000))
    for z in range(-164000, -115000, 8000):
        s.taken.append((41500, z, 9000))
    m.box(-6000, 6000, -1000, 5200, -24000, 24000, facade, tile=(6000, 5200), top=concrete)
    for k in range(8):
        z = -24000+k*6000
        for dz, up in ((0, 1), (3000, -1)):
            y0, y1 = (5600, 8200) if up > 0 else (8200, 5600)
            m.face([(-9500, y0+900, z+dz), (7000, y0, z+dz), (7000, y1, z+dz+3000), (-9500, y1+900, z+dz+3000)], white, both=True)
        strut(m, (-8500, -500, z), (-8500, 6400, z), 450, white)
    sign = s.sign('MOJAVE', ORANGE, CREAM)
    m.face([(-9600, 11600, 6000), (-9600, 11600, -6000), (-9600, 8600, -6000), (-9600, 8600, 6000)], sign, lit=False, both=True)
    # Control tower.
    def tower(at, h=15000):
        m = s.world(at)
        s.taken.append((at[0], at[2], 4000))
        m.lathe([(2600, -1500), (1500, 3000), (1200, h), (3600, h+1800), (4200, h+4200), (4600, h+4600), (1500, h+5600), (0, h+5800)],
                10, [concrete, white, white, facade, white, white, white], around=5)
        m.lathe([(4250, h+4100), (4300, h+4300)], 10, None, colour=rgb(ORANGE), lit=False)
        strut(m, (0, h+5600, 0), (0, h+9500, 0), 200, s.dark)
        bulb(m, (0, h+9600, 0), red, 1200)
        r = s.mover('Radar%d' % len(t.models), (at[0], at[1]+h+7600, at[2]))
        r.box(-2200, 2200, -300, 500, -120, 120, s.dark)
        r.box(-200, 200, -500, 600, -200, 200, colour=rgb(ORANGE))
        t.motion.spin(r, 'y', 150)
    tower((12000, -600, -128000))
    for k, z in enumerate((-108000, -94000, -80000)):
        jet(s.world((40000+k*1500, -700, z), -70+k*12), s, 1.1, (ORANGE, TEAL, 'c8283a')[k])
        s.taken.append((40000+k*1500, z, 6000))
    # Apron floodlights.
    for i in span(262, 20)[::4]:
        m = s.model(i, -(s.reach(i)+1500))
        m.box(-120, 120, -1500, 6000, -120, 120, s.dark, sides='lrfb')
        m.box(-700, 700, 6000, 6400, -300, 300, s.dark)
        bulb(m, (0, 5900, 0), lamp, 1100)

    # ---- boneyard chicanes ----
    for k, i in enumerate(range(21, 37, 2)):
        side = 1 if k % 2 else -1
        p = s.at(i, side*(8500+rng.uniform(0, 3000)))
        if s.free(p, 4200):
            jet(s.world((p[0], s.floor_at(p[0], p[2])-500, p[2]), rng.uniform(0, 360), roll=rng.uniform(-6, 6)), s, .8,
                ('8a8f98', 'b5562a', '4f7f86')[k % 3], broken=k % 3 == 0)
    for i in (24, 30, 36):
        # Stripped airframe hoops stand over the chicane.
        s.arch(i, s.plain, 5200, 450, 1300, 10)
        s.shade(i, .7)

    # ---- jetway ----
    s.tunnel(38, 47, ['panels', 'glass', 'panels'], ['lamps', 'lamps', 'skylight'], .55, (1.05, .95, .85), 3, .85)
    for i in (39, 42, 45):
        for side in (-1, 1):
            s.r.sections[i].walls[side][1].colour = np.array([1.1, 1.05, 1])
    s.shell(38, 38, white); s.shell(40, 41, white); s.shell(43, 44, white); s.shell(46, 47, white)
    s.ribs(range(38, 49), white, 300)
    s.portal(38, white, 1000)
    s.portal(47, white, 1000, front=True)
    board(s.model(38), -2400, 2400, 2700, 3900, -700, s.sign('GATE 12', '20242a', 'ffb21a'))

    # ---- canyon ----
    s.bank(50, 64, -1, rock, sand, 2200, 9000, 12000)
    s.bank(54, 60, 1, rock, sand, 3000, 4500)
    s.bank(66, 79, 1, rock, sand, 2200, 10000, 12000)
    s.bank(70, 75, -1, rock, sand, 3500, 3500)
    for i in (53, 66, 79):
        m = s.model(i)
        w = s.reach(i)+1800
        pts = [(w*math.cos(a), -2500+ 8200*math.sin(a)**.8, 0) for a in np.linspace(0, math.pi, 9)]
        m.tube(pts, [1500, 1300, 1100, 950, 900, 950, 1100, 1300, 1500], 6, rock, around=2, up=(0, 0, 1))
        s.shade(i, .55)
    s.tunnel(80, 84, 'rock', 'rockroof', .6, (1.2, .95, .75), 2, .85)
    s.vault(80, 84, [(1500, -2500), (2200, 2500), (800, 4800), (0, 5600)], rock, 1., lit=True, rough=500, ends=rock)

    # ---- the climb: dishes and tanks ----
    def dish(at, r=5000, heading=0, name=None):
        m = s.world(at, heading)
        m.lathe([(r*.35, -2000), (r*.18, r*.9), (r*.25, r)], 8, concrete)
        d = s.mover(name, (at[0], at[1]+r*1.15, at[2])) if name else s.world((at[0], at[1]+r*1.15, at[2]), heading)
        d.move(d.place, 0 if name else heading, pitch=-50)
        d.lathe([(0, 0), (r*.5, r*.12), (r, r*.45)], 12, white, both=True, around=4)
        for a in range(3):
            c, e = math.cos(a*2.09)*r*.8, math.sin(a*2.09)*r*.8
            strut(d, (c, r*.3, e), (0, r*.9, 0), r*.03, s.dark)
        d.box(-r*.08, r*.08, r*.85, r, -r*.08, r*.08, colour=rgb(ORANGE))
        if name:
            t.motion.spin(d, 'y', 900)
    for k, (i, side) in enumerate(((86, 1), (90, 1), (93, -1), (88, -1))):
        p = s.at(i, side*11000)
        if s.free(p, 5000):
            dish((p[0], s.floor_at(p[0], p[2]), p[2]), 4200, 200+k*40, 'Dish%d' % k if k % 2 == 0 else None)

    # ---- mission control ----
    s.tunnel(99, 108, 'control', ['truss', 'lamps'], .6, (.85, 1.05, .9), 2, .9)
    s.shell(99, 108, white, 400, roof=concrete)
    s.portal(99, white, 1200); s.portal(108, white, 1200, front=True)
    board(s.model(99), -2600, 2600, 2900, 4200, -700, s.sign('CONTROL', '10241a', '6dff9a'))

    # ---- launch ramp ----
    for i in range(110, 121, 2):
        s.arch(i, s.tex(111), 4800, 420, 900, square=True, colour=1.4)
    for side in (-1, 1):
        s.follow(110, 120, side, lambda k, i: [(500, -200), (500, 500)], s.tex(111), both=True, level=False)

    # ---- summit pad ----
    s.skin(121, 132, high=['glass', 'air'], roof=['skylight', 'air'])
    s.ribs(range(121, 134, 2), white, 400, 200)
    pad = V(-11000, 41500, 236000)
    m = s.world(pad)
    m.lathe([(9500, -46000), (8600, -30000), (8000, -15000), (7500, -3000), (7000, 0), (0, 0)], 8, [rock, rock, rock, concrete, concrete], around=6)
    for x in (-1500, 1500):
        for z in (-1500, 1500):
            strut(m, (x+4200, 0, z), (x*.7+4200, 24000, z*.7), 350, s.tex(111))
    for y in range(3000, 24000, 4000):
        m.box(2900, 5500, y, y+300, -1300, 1300, s.tex(111))
        strut(m, (3000, y, 0), (1500, y, 0), 300, s.dark)
    bulb(m, (4200, 24800, 0), red, 1500)
    ship = s.mover('Liftoff', pad+V(-800, 800, 0))
    rocket(ship, s, 30000, 2100)
    y, x = np.mgrid[:64, :32]
    u, v = abs(x-15.5)/16, y/63
    fire = t.texture('fire', mix(rgb('fff0b0'), 'ff5a10', np.minimum(1, u+v))* (np.clip(1-u/(1-.7*v), 0, 1)*(1-v)**.7)[..., None], kind='glow')
    burn = s.mover('LiftoffFire', ship.place)
    for w in (V(1800, 0, 0), V(0, 0, 1800)):
        burn.face([-w, w, w*1.8-V(0, 14000, 0), -w*1.8-V(0, 14000, 0)], fire, glow=True, both=True, lit=False)
    p0 = ship.place.copy()
    flight = [(f, p0+V(0, h, 0)) for f, h in ((0, 0), (20, 300), (60, 5000), (110, 22000), (170, 70000), (230, 160000))]
    t.motion.keys(ship, flight, trigger=112, lap=2, wait=True, earlier=True)
    t.motion.keys(burn, flight, trigger=112, lap=2)

    # Two more stacks on their pads east of the climb.
    for k, (x, z) in enumerate(((52000, 175000), (48000, 215000))):
        g = s.floor_at(x, z)
        s.taken.append((x, z, 8000))
        m = s.world((x, g, z))
        m.box(-6000, 6000, -6000, 1500, -6000, 6000, concrete, sides='lrfbt')
        for y in range(1500, 25500, 4000):
            m.box(3500, 6000, y, y+4000, -1200, 1200, s.tex(111), sides='lrfbt', colour=1.4)
        bulb(m, (4700, 26500, 0), red, 1500)
        rocket(s.world((x-500, g+1500, z)), s, 28000, 2000)

    # ---- the drop ----
    s.cliff(rock, 1.05)
    for f in (.3, .45, .6):
        s.marker(T.DROP, f, (1, .55, .15), lamp, 4300)

    # ---- desert straight and hangars ----
    for k, i in enumerate(range(144, 200, 5)):
        side = 1 if k % 2 else -1
        m = s.spot(i, side, 22000, 9000)
        if m:
            crag(m, rng.uniform(6000, 9000), rng.uniform(9000, 20000), rock, rng, 7, ((1.2, -.3), (.8, .3), (.7, .9), (.6, 1)), cap=sand, around=7000)

    def hangar(a, b, label, w=7000, h=11000):
        shape = [(w, -1500), (w, h*.45), (w*.6, h*.85), (0, h)]
        s.vault(a, b, shape, [s.hangarwall, truss_t, truss_t], lambda k, j: (.75, .6, .55)[j]+.1*(k % 2), ends=s.hangarwall,
                ribs=s.dark, every=2)
        for side in (-1, 1):
            s.follow(a, b, side, lambda k, i: [(-300, -300), (w, -300)], concrete, colour=.8, lit=False, both=True)
        for i in span(a, b):
            s.r.sections[i].light = .7
            s.r.sections[i].tint = (1.1, 1, .9)
        c = s.r.sections[(a+b)//2].centre
        for dz in (-8000, 0, 8000):
            s.taken.append((c[0], c[2]+dz, 11000))
        board(s.model(a), -3000, 3000, 5200, 6700, -150, s.sign(label, '20242a', CREAM))
        for i in span(a, b)[1::2]:
            m = s.model(i)
            for x in (-4000, 4000):
                bulb(m, (x, h*.8, 0), lamp, 1600)
    s.hangarwall = t.texture('hangarwall', tint(material(109), 'b8b0a0', .9))
    truss_t = t.texture('trusswall', tint(material(111), '8a8580', .85))
    hangar(157, 163, 'HANGAR 18')
    for side in (-1, 1):
        c = s.at(160.5, side*6800, -300)
        jet(s.world(c, 180 if side > 0 else 0), s, .62, TEAL if side > 0 else ORANGE)

    # Wind tunnel: a great fan turning beside the road.
    s.tunnel(169, 173, 'hangar', 'lamps', .7, (.85, 1, 1.2), 2, 1.05)
    s.skin(170, 172, high='glass', sides=(1,))
    s.shell(169, 169, s.plain, 300); s.shell(173, 173, s.plain, 300)
    s.ribs(range(170, 174), s.plain, 350)
    c = s.at(171.5, 9000, 5000)
    m = s.world(c, 90)
    hoop(m, 5200, 900, 5000, s.plain, 14)
    m.box(-3000, 3000, -9000, -5600, -2300, 2300, concrete)
    fan = s.mover('WindFan', c)
    for k in range(6):
        a = k*math.pi/3
        d, e = V(0, math.cos(a), math.sin(a)), V(.3, -math.sin(a), math.cos(a))
        fan.face([d*800-e*500, d*5000-e*900, d*5000+e*700, d*800+e*500], s.dark, both=True)
    fan.tube([(-900, 0, 0), (900, 0, 0), (1800, 0, 0)], [1000, 1000, 0], 8, None, colour=rgb(ORANGE), ends=True)
    t.motion.spin(fan, 'x', 40)

    # Fuel farm seen through the third hall's frame.
    s.skin(180, 184, high='glass', roof=['truss', 'skylight'])
    s.ribs(range(180, 186), s.dark, 400)
    for k in range(6):
        side = 1 if k % 2 else -1
        p = s.at(179+k*1.3, side*(11000+(k % 3)*2500))
        g = s.floor_at(p[0], p[2])
        m = s.world((p[0], g, p[2]))
        s.taken.append((p[0], p[2], 4000))
        prof = [(3200*math.sin(a)+1, 6500-3200*math.cos(a)) for a in np.linspace(.15, math.pi, 7)]
        m.lathe(prof[:-1]+[(0, 9700)], 10, white, colour=[1, 1, (1.5, .75, .4), 1, 1, 1], around=4)
        for a in range(4):
            strut(m, (2600*math.cos(a*1.57), -500, 2600*math.sin(a*1.57)), (2600*math.cos(a*1.57), 6000, 2600*math.sin(a*1.57)), 300, s.dark)

    # ---- runway to the leap ----
    s.surface(186, 203, 'runway')
    chase = [s.glow('chase%d' % k, 'fff0c0', 2, (3, ''.join('1' if j == k else '0' for j in range(4)))) for k in range(4)]
    for k, i in enumerate(range(186, 204)):
        m = s.model(i)
        for side in (-1, 1):
            x = side*(s.reach(i)+500)
            m.box(x-80, x+80, -800, 900, -80, 80, s.dark, sides='lrfb')
            bulb(m, (x, 1100, 0), chase[k % 4], 900)
    s.gate(198, s.tex(111), s.sign('RUNWAY 36', '20242a', 'ffb21a'), lamp=red)
    for f in (.2, .4, .6, .8):
        s.marker(T.LEAP, f, (1, .55, .15), lamp)
    # Buttes standing in the gorge either side of the flight.
    for k, f in enumerate((.15, .3, .45, .6, .72, .85)):
        p, _ = T.crossing(s.r, T.LEAP, f)
        side = 1 if k % 2 else -1
        x = p[0]+side*(13000+3000*(k % 3))
        g = s.floor_at(x, p[2])
        crag(s.world((x, g-1000, p[2])), 5500, p[1]-g+rng.uniform(2000, 9000), rock, rng, 7,
             ((1.3, 0), (.9, .35), (.75, .85), (.6, 1)), cap=sand, around=7000)
    # A trestle bridge far below in the gorge, and a chase plane.
    m = s.world((-28362, -7000, -28000))
    for x in range(-40000, 40000, 10000):
        m.box(x, x+10000, -800, 0, -1500, 1500, s.tex(111), tile=5000, sides='fbtu')
    for x in range(-36000, 36001, 9000):
        m.box(x-500, x+500, -12000, -800, -900, 900, concrete, sides='lrfb')
    for k, side in enumerate((-1, 1)):
        p, _ = T.crossing(s.r, T.LEAP, .1)
        pl = s.mover('Chase%d' % (k+1), p)
        jet(pl, s, .55, (ORANGE, TEAL)[k])
        keys = [(f, T.crossing(s.r, T.LEAP, u)[0]+V(side*(9000+6000*u), 1500+9000*u*u, 14000-30000*max(0, u-.7)), (180, -10*u, side*50*u))
                for f, u in ((0, 0), (40, .3), (80, .6), (120, .9), (170, 1))]
        keys[-1] = (200, keys[-1][1]+V(side*30000, 20000, -40000), (180-side*40, -20, side*50))
        t.motion.keys(pl, keys, trigger=196, lap=k+1)

    # ---- solar farm and motel strip ----
    for i in range(210, 233, 2):
        for side in (-1, 1):
            m = s.spot(i, side, 5000+(i % 4)*800, 2600)
            if m:
                for dx in (0, side*5500):
                    m.face([(dx-2200, 2600, 1500), (dx+2200, 2600, 1500), (dx+2200, 900, -1500), (dx-2200, 900, -1500)], solar, both=True)
                    m.box(dx-100, dx+100, -500, 1700, -100, 100, s.dark, sides='lrfb')
    for i, label, col in ((214, 'MOTEL', 'ff4fa0'), (222, 'EAT', '40e0ff'), (229, 'GAS', 'ffb21a')):
        m = s.model(i, s.reach(i)+3500)
        m.box(-200, 200, -2000, 5000, -200, 200, s.dark, sides='lrfb')
        neon = t.texture(label, glow(written(64, 32, label, height=18, weight=1.2), col, 2.5, .8, 1.6), kind='glow', own=True)
        t.motion.flash(neon, 6, '1111110-1' if i != 222 else '11101111110')
        m.box(-2300, 2300, 4800, 7200, -150, 150, colour=(.12, .1, .14))
        m.face([(-2200, 7100, -200), (2200, 7100, -200), (2200, 4900, -200), (-2200, 4900, -200)], neon, glow=True, lit=False, both=True)

    # ---- the southern bend round the big dish ----
    dish((0, -900, -166000), 11000, name='BigDish')
    s.taken.append((0, -166000, 13000))
    # Grandstands on the inside of the bend.
    crowd = t.texture('crowd', mix(canvas(64, 64, '3a3436'), 'e8d8c0', (noise(64, 64, 3, 8, 1) > .55)*.8) *
                      (.6+.4*((np.mgrid[:64, :64][0] % 16) > 4))[..., None])
    for a, b in ((238, 245), (250, 257)):
        s.follow(a, b, -1, lambda k, i: [(1500, -1500), (1500, 1200), (6500, 5200), (6500, 8200), (500, 9000)],
                 [white, crowd, white, white], both=True)
        for i in range(a, b+2, 2):
            m = s.model(i, -(s.reach(i)+6600))
            m.box(-200, 200, -1500, 8300, -200, 200, s.dark, sides='lrfb')
            strut(m, (0, 5200, 0), (5500, 8900, 0), 250, s.dark)
    for k, i in enumerate(range(236, 260, 3)):
        m = s.spot(i, 1, 6000, 3500)
        if m:
            # Roadside cabins.
            m.box(-2500, 2500, -800, 2600, -3500, 3500, white, top=concrete)
            m.box(-3200, 3200, 2600, 3000, -4000, 4000, None, colour=rgb((ORANGE, TEAL)[k % 2]))
            m.face([(-2560, 2200, 2500), (-2560, 2200, -2500), (-2560, 600, -2500), (-2560, 600, 2500)], facade)
    for k in range(2):
        pl = s.mover('Patrol%d' % (k+1), (0, 26000+k*2500, -150000))
        jet(pl, s, .9, (TEAL, ORANGE)[k])
        s.circle(pl, 30000+k*5000, 700, phase=k*30)
    s.scatter(30, (-80000, 80000, -240000, -60000), 2200, lambda m, k: card(m, (0, -300, 0), 3600, 4400, tree))
    s.scatter(10, (-80000, 80000, -240000, 280000), 12000,
              lambda m, k: crag(m, 8000, rng.uniform(8000, 18000), rock, rng, 7, ((1.2, -.3), (.8, .3), (.7, .9), (.6, 1)), cap=sand, around=7000))

    s.scatter(40, (-70000, 0, 10000, 215000), 2200, lambda m, k: card(m, (0, -300, 0), 3600, 4200+900*(k % 3), tree))
    t.menu_landmarks = miniature
    t.opening_view = (0, 30, 5000)
    return s.finish()


def miniature(m, road, project):
    cream, orange, teal, sand = map(rgb, ('f4ecd8', 'f26a1b', '2fa8a8', 'c98a50'))
    m.move(project(V(-11000, 41500, 236000)))
    m.lathe([(30, -60), (26, 0), (0, 0)], 6, colour=[sand, cream])
    m.lathe([(11, 0), (11, 90), (7, 120), (0, 150)], 6, colour=[cream, orange, cream])
    m.move(project(V(0, 0, -164000)))
    m.lathe([(16, -20), (8, 50), (60, 80), (52, 82), (0, 62)], 8, colour=[cream, teal, cream, orange])
    m.move(project(V(44000, 0, -138000)))
    m.box(-14, 14, -20, 20, -40, 40, colour=teal)
    m.box(-20, 20, 20, 28, -44, 44, colour=cream)
    for f in (.35, .65):
        p, d = T.crossing(road, T.LEAP, f)
        m.move(project(p))
        hoop(m, 26, 9, 0, None, 8, orange, lit=False)
