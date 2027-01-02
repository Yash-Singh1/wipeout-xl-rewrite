"""Triton Deep. A research station on the edge of an ocean trench: glass
tubes over the reef, a climb up the seamount to the moon pool under the
surface, a plunge down the wall and a current across the trench."""
import math
import numpy as np
from kit import strut, V
from kit.paint import canvas, grain, mask, mix, noise, rgb, written
from . import _terminal as T
from ._terminal import Site, board, bulb, card, crag, hoop, material, repeat, span, tint

YELLOW, AQUA = 'ffc21a', '5ff0e0'


def tiles(s):
    t = s.t
    steel = repeat(tint(material(101, 128, 64), '6f8794', .8), 2)
    T.wall(t, 'rail', T.rail(steel, YELLOW, 'd8f4f0'))
    s.skin(0, 268, low='rail')
    T.wall(t, 'guide', T.guide(steel, AQUA))
    # Acrylic tube: slim hoops and a few glints on the pane.
    frame, a = T.glazing(384, 128, 'b8c4c0', panes=2, bar=12, edge=7)
    y, x = np.mgrid[:128, :384]
    glint = (abs((x % 192) - 60 - y*.5) < 5) & (y > 20) & (y < 80)
    frame[glint] = rgb('bff6ff')
    T.wall(t, 'tube', frame, a | glint)
    frame, a = T.glazing(128, 128, 'b8c4c0', panes=1, bar=8, edge=6, rows=1)
    T.floor(t, 'canopy', frame, a)
    name = mix(canvas(384, 128, '0d3446'), AQUA, written(384, 128, 'TRITON', height=70, weight=1.2, slant=.15))
    name[:10] = name[-10:] = rgb(YELLOW)
    T.wall(t, 'name', grain(name, .05))
    T.wall(t, 'hull', repeat(material(8, 128), 3))
    T.wall(t, 'hulltall', material(8, 128))
    # Portholes down a pressure hull.
    y, x = np.mgrid[:128, :384]
    d = np.hypot((x % 128)-64, y-64)
    ports = repeat(tint(material(8, 128), '8fa3ad', .85, .7), 3)
    ports[d < 40] = rgb('2a3238')
    ports[(d < 40) & (d > 34)] = rgb(YELLOW)
    T.wall(t, 'ports', ports, d > 28)
    y, x = np.mgrid[:128, :128]
    ceil = tint(material(101, 128), '5d7380', .8)
    for c in (32, 96):
        ceil[np.hypot(x-c, y-64) < 8] = rgb('d8fff8')
    T.floor(t, 'lamps', ceil)
    T.wall(t, 'lab', tint(material(7, 128), '4fb8c8', .55)*1.2)
    T.wall(t, 'rock', repeat(material(10, 128)*1.5, 2))
    T.floor(t, 'rockroof', material(10, 128)*1.3)
    T.wall(t, 'reef', repeat(material(9, 128, 64), 4))
    # Grating over the vents in the last hall.
    y, x = np.mgrid[:256, :128]
    grate = canvas(128, 256, '39464e') * (.5+.7*(((x % 16) < 5) | ((y % 32) < 6)))[..., None]
    grate[:, :10] = rgb(YELLOW)*.8
    T.floor(t, 'grate', grain(grate, .1))


def caustics(t):
    y, x = np.mgrid[:64, :64] * (2*np.pi/64)
    bed = tint(material(11), '5f7f88', .7, .6)
    warp = noise(64, 64, 24, 5, 2)
    frames = []
    for ph in np.arange(12)*2*np.pi/12:
        a = np.sin(2*x+y+6*warp+ph) + np.sin(-x+2*y+5*warp-ph)
        c = np.clip(1-abs(a)*1.3, 0, 1)**2
        frames.append(bed*.8 + c[..., None]*rgb('7fe8e0')*.13)
    return t.flipbook('caustics', frames, 4)


def surface(t):
    y, x = np.mgrid[:64, :64] * (2*np.pi/64)
    warp = noise(64, 64, 16, 9, 3)
    frames = []
    for ph in np.arange(12)*2*np.pi/12:
        a = .5+.25*np.sin(2*x+3*y+6*warp+ph)+.25*np.sin(4*x-2*y+5*warp-ph)
        frames.append(mix(rgb('2a86a0'), 'a8e8ee', a**2.5*.8))
    return t.flipbook('surface', frames, 4)


def bubbles(t):
    rng = np.random.default_rng(3)
    drops = rng.random((26, 3))
    y, x = np.mgrid[:128, :32]
    frames = []
    for f in range(16):
        img = np.zeros((128, 32))
        for u, v, r in drops:
            cy = (v*128 - f*8) % 128
            cx = 16 + (u-.5)*18 + 2*math.sin(f/16*2*np.pi+u*9)
            d = np.hypot(x-cx, y-cy)
            img += np.exp(-((d-(.8+r*1.4))/.6)**2)*.7
        frames.append(np.clip(img, 0, 1)[..., None]*rgb('9fe4f4')*.8*np.sin(y/127*np.pi)[..., None])
    return t.flipbook('bubbles', frames, 3, kind='glow')


def kelp(t):
    def draw(d):
        for k, x0 in enumerate((10, 22, 34, 46, 55)):
            pts = [(x0+4*math.sin(j*.9+k), 128-j*12) for j in range(11-k % 3)]
            d.line(pts, 2.5)
            for j, (x, y) in enumerate(pts[1:-1]):
                o = 7 if j % 2 else -7
                d.poly([(x, y), (x+o, y-9), (x+o*.4, y+2)])
    a = mask(64, 128, draw)
    return t.texture('kelp', grain(mix(canvas(64, 128, '2f5a2a'), '8a9a3a', noise(64, 128, 10, 2)), .15), kind='cut', alpha=a)


def fan_coral(t):
    def draw(d):
        rng = np.random.default_rng(8)
        def limb(x, y, a, n, w):
            x2, y2 = x+math.sin(a)*n, y-math.cos(a)*n
            d.line([(x, y), (x2, y2)], w)
            if w > 1.6:
                for o in (-.45, .4):
                    limb(x2, y2, a+o+rng.uniform(-.15, .15), n*.78, w*.72)
        limb(32, 64, 0, 13, 6)
    return t.texture('fancoral', grain(canvas(64, 64, 'e0607a'), .2), kind='cut', alpha=mask(64, 64, draw))


def manta(m, k=1., top=(.16, .24, .34)):
    P = lambda x, y, z: (x*k, y*k, z*k)
    for s in (-1, 1):
        m.face([P(0, 300, 1800), P(s*1800, 250, 900), P(s*4200, 700, -600), P(s*1500, 100, -900)], colour=top, both=True)
        m.face([P(0, 300, 1800), P(s*1500, 100, -900), P(0, 200, -1500)], colour=top, both=True)
        m.face([P(0, -150, 1700), P(s*1500, -50, -900), P(0, -150, -1400)], colour=(.75, .82, .85), both=True)
        m.face([P(s*500, 200, 1700), P(s*800, 100, 2500), P(s*900, 200, 1500)], colour=top, both=True)
    m.face([P(-80, 200, -1400), P(80, 200, -1400), P(0, 200, -5000)], colour=top, both=True)


def whale(m, skin, k=1.):
    P = lambda x, y, z: (x*k, y*k, z*k)
    m.tube([P(0, 0, -9000), P(0, 200, -5000), P(0, 300, 0), P(0, 0, 4500), P(0, -300, 7000), P(0, -500, 8000)],
           [r*k for r in (300, 1300, 2300, 2100, 1300, 0)], 8, skin, colour=(.7, .85, 1.05), around=2)
    for s in (-1, 1):
        m.face([P(0, 0, -8200), P(s*3800, 300, -10600), P(s*1200, 0, -10300), P(0, 0, -9600)], skin, both=True, colour=(.7, .85, 1.05))
        m.face([P(s*1800, -900, 3000), P(s*5200, -2600, 0), P(s*4600, -2500, -900), P(s*1800, -1000, 1200)], colour=(.7, .78, .82), both=True)


def sub(m, s, k=1.):
    P = lambda x, y, z: (x*k, y*k, z*k)
    m.tube([P(0, 0, -2600), P(0, 0, -1500), P(0, 0, 1200), P(0, 0, 2000), P(0, 0, 2400)],
           [r*k for r in (250, 800, 850, 600, 0)], 8, s.tex(8), around=2, ends=True)
    m.box(-300*k, 300*k, 700*k, 1500*k, -600*k, 600*k, s.tex(8), taper=.8)
    m.box(-1300*k, 1300*k, -60*k, 60*k, -2500*k, -1900*k, colour=(.9, .3, .15))
    bulb(m, P(0, 0, 2500), s.lamp, 1300*k)


def jelly(m, tex, r=1200):
    m.lathe([(r, 0), (r*.85, r*.6), (r*.4, r*.95), (0, r)], 8, None, colour=(.85, .5, .95), lit=False, both=True)
    bulb(m, (0, r*.3, 0), tex, r*2.4)
    for a in range(5):
        x, z = r*.6*math.cos(a*1.26), r*.6*math.sin(a*1.26)
        m.face([(x-90, 0, z), (x+90, 0, z), (x*1.3, -r*2.6, z*1.3)], colour=(.7, .45, .9), both=True, lit=False)


def make():
    s = Site(1, plates=3)
    t, rng = s.t, s.rng
    T.horizon(t, 1, -24, 34, roll=-300, zenith='7fd0dc', below='1c3a48')
    tiles(s)
    hull, coral, rock = s.tex(8), s.tex(9, 96), t.texture('rock', tint(material(10, 96), '4f7480', .5)*1.1)
    steel = t.texture('steel', tint(material(101), '7890a0', .8))
    bed, fizz, weed, fans = caustics(t), bubbles(t), kelp(t), fan_coral(t)
    s.lamp = lamp = s.glow('lamp', 'bff8ff')
    warm = s.glow('warm', 'ffc860')
    pink = s.glow('pink', 'e070ff', 2)
    vent = s.glow('vent', 'ff6a20', 2, (4, '1-11-1-'))
    y, x = np.mgrid[:64, :32]
    shaft = t.texture('shaft', (np.clip(1-abs(x-15.5)/15, 0, 1)**2 * (1-y/63)**1.3)[..., None]*rgb('8fe8ff')*.55, kind='glow')
    skin = t.texture('skin', tint(material(10), '56708a', 1, .6))

    s.gorge = 22000
    s.terrain(bed, rock, colour=(.85, 1, 1.05))
    s.deck(steel, 800, piers=steel, every=3, pier=450)

    def dome(at, r, h=None):
        h = h or r*.8
        m = s.world(at)
        s.taken.append((at[0], at[2], r))
        m.lathe([(r*.7, -3000), (r, 0), (r, r*.35)], 12, [steel, hull], around=6)
        m.lathe([(r, r*.35), (r*.99, r*.35+r*.12)], 12, None, colour=(1, .85, .5), lit=False)
        prof = [(r*math.cos(a), r*.47+h*math.sin(a)) for a in np.linspace(0, math.pi/2, 5)]
        prof[-1] = (0, r*.47+h)
        m.lathe(prof, 12, s.glassdome, around=6, lit=False, colour=.9)
        strut(m, (0, r*.47+h-100, 0), (0, r*.47+h+r*.6, 0), r*.05, steel)
        bulb(m, (0, r*1.07+h, 0), lamp, r*.3)
        return m
    y, x = np.mgrid[:64, :64]
    grid = ((x % 16) < 2) | ((y % 16) < 2) | (((x+y) % 32) < 2)
    s.glassdome = t.texture('dome', np.where(grid[..., None], rgb('d8c070'), mix(rgb('1f6f88'), '9ff0e8', noise(64, 64, 16, 4)*.8)))

    def on(x, z, up=0):
        return (x, s.floor_at(x, z)+up, z)

    def tube(a, b):
        s.skin(a, b, high='tube', roof='canopy')
        s.ribs(span(a, b)[::3], steel, 200, 200)

    def rays(i, side, n=3):
        for k in range(n):
            m = s.model(i+k*2.3, side*(6000+k*3500))
            h = 26000
            m.face([(-5000, h, 0), (-1000, h, 0), (4000, -2000, 0), (-2000, -2000, 0)], shaft, glow=True, both=True, lit=False)

    def fizzes(i, side, out=2500, h=7000):
        m = s.model(i, side*(s.reach(int(i))+out))
        card(m, (0, -1500, 0), h/4, h, fizz, glow=True)

    # ---- the station ----
    tube(262, 4)
    for i in (264, 268, 3):
        s.skin(i, i, high='name', sides=(-1,))
    s.gate(T.START, hull, s.sign('TRITON 9', '0d3446', AQUA), lamp=lamp)
    dome(on(46000, -150000), 9000)
    dome(on(44000, -124000), 6000)
    dome(on(13000, -140000), 7000)
    m = s.world((0, 0, 0))
    m.tube([on(46000, -150000, 2500), on(44000, -124000, 2500)], 1300, 8, hull, around=2)

    # ---- reef and kelp forest ----
    for k, i in enumerate(range(13, 38)):
        side = 1 if k % 2 else -1
        m = s.spot(i, side, rng.uniform(4500, 8000), 3600)
        if m:
            crag(m, rng.uniform(1800, 3200), rng.uniform(1500, 4500), coral, rng, 6, ((1, -.3), (.9, .5), (.5, 1)), .3, colour=1.5)
            card(m, (0, 1200, 0), 4500, 4500, fans, [1, (.8, 1.1, 1.6), (1.3, 1.2, .6)][k % 3])
    for i in (23, 29, 33):
        # Coral arches over the chicane.
        m = s.model(i)
        w = s.reach(i)+2200
        m.tube([(w*math.cos(a), -2000+7000*math.sin(a), 0) for a in np.linspace(0, math.pi, 8)], 800, 6, coral, around=2, up=(0, 0, 1))
    s.scatter(60, (-10000, 60000, -110000, 20000), 2600,
              lambda m, k: card(m, (0, -500, 0), 4500, rng.uniform(9000, 16000), weed))
    school(s, 'School1', s.at(18, -9000, 5000), 6000, 400)
    school(s, 'School2', s.at(30, 10000, 6000), 7000, 500, True)

    s.skin(21, 36, low='reef')
    s.skin(217, 232, low='reef')

    # ---- pressure hull ----
    s.tunnel(38, 47, ['hull', 'ports', 'ports'], 'lamps', .55, (.8, 1, 1.1), 3, .9)
    for i in (38, 41, 44, 47):
        s.shell(i, i, hull, 300)
    s.ribs(range(38, 49), hull, 300)
    s.portal(38, hull, 1100); s.portal(47, hull, 1100, front=True)
    board(s.model(38), -2400, 2400, 2800, 4000, -700, s.sign('LOCK 2', '20242a', YELLOW))

    # ---- up the seamount ----
    s.bank(50, 64, -1, rock, coral, 2200, 8000, 12000)
    s.bank(67, 79, 1, rock, coral, 2200, 9000, 12000)
    tube(56, 63)
    tube(70, 77)
    for i in range(50, 96, 3):
        side = 1 if (i//3) % 2 else -1
        m = s.spot(i, side, rng.uniform(4500, 9000), 3600)
        if m:
            crag(m, 2500, rng.uniform(5000, 12000), rock, rng, 6, ((1.2, -.5), (.8, .5), (.4, 1)), .3, cap=coral)
    for i in (52, 66, 84, 92):
        rays(i, 1 if i % 4 else -1)
    s.tunnel(80, 84, 'rock', 'rockroof', .55, (.75, .95, 1.1), 2, .85)
    s.vault(80, 84, [(1500, -2500), (2200, 2500), (800, 4800), (0, 5600)], rock, 1., lit=True, rough=500, ends=rock)
    for k, i in enumerate((86, 89, 92, 95)):
        p = s.at(i, (1 if k % 2 else -1)*7000, 4000+k*500)
        j = s.mover('Jelly%d' % k, p)
        jelly(j, pink, 1300+200*k)
        t.motion.keys(j, [(0, p), (90, p+V(800, 2500, 0)), (180, p)], phase=k*40)

    # ---- laboratory ----
    s.tunnel(99, 108, ['lab', 'hulltall'], 'lamps', .6, (.8, 1, 1.1), 2, .9)
    s.shell(99, 108, hull, 400)
    s.portal(99, hull, 1200); s.portal(108, hull, 1200, front=True)

    # ---- the moon pool under the surface ----
    tube(110, 120)
    s.skin(121, 132, high='air', roof='air')
    for i in range(122, 133, 2):
        m = s.model(i, upright=False)
        w = s.reach(i)+600
        for side in (-1, 1):
            strut(m, (side*w, -500, 0), (side*w, 4500, 0), 400, hull)
            strut(m, (side*w, 4500, 0), (side*w*.4, 6500, 0), 350, hull)
            bulb(m, (side*w*.4, 6300, 0), warm, 900)
    c = V(-11000, 40000, 236000)
    m = s.world(c)
    m.lathe([(8000, -44000), (6500, -25000), (5500, -8000), (6000, 0), (6000, 2500), (0, 2500)], 10,
            [rock, rock, rock, hull, steel], around=5)
    m.lathe([(6000, 2500), (5200, 6500), (3000, 9500), (0, 10500)], 10, s.glassdome, around=5, lit=False)
    for a in range(6):
        d = V(math.cos(a*1.047), 0, math.sin(a*1.047))
        strut(m, d*5800+V(0, 2500, 0), d*2500+V(0, 16000, 0), 300, steel)
    hoop(s.world(c+V(0, 16000, 0), pitch=90), 2300, 500, 600, hull, 10)
    bulb(s.world(c), (0, 16000, 0), warm, 3000)
    w = s.mover('Whale', (-11000, 55000, 225000))
    whale(w, skin, 1.1)
    s.circle(w, 30000, 1400, bank=6)

    # ---- the plunge ----
    s.cliff(rock, 1.1)
    for f in (.3, .45, .6):
        s.marker(T.DROP, f, (.3, 1, .9), lamp, 4300)
    for k in range(6):
        p, _ = T.crossing(s.r, T.DROP, .2+k*.1)
        a = k*2.4
        card(s.world(p+V(6500*math.cos(a), -4000, -3000-2000*abs(math.sin(a)))), (0, 0, 0), 2500, 10000, fizz, glow=True)

    # ---- sea floor straight ----
    for i in range(143, 157, 2):
        fizzes(i, 1 if i % 4 == 1 else -1)
    # A wreck on the right of the straight.
    wreck(s, on(-46000, 185000, 1500), 20)

    def habitat(a, b, label, w, h, wall, light):
        shape = [(w, -1500), (w, h*.4), (w*.65, h*.85), (0, h)]
        s.vault(a, b, shape, wall, lambda k, j: (.8, .7, .6)[j]+.12*(k % 2), ends=wall, ribs=steel, every=2)
        for side in (-1, 1):
            s.follow(a, b, side, lambda k, i: [(-300, -300), (w, -300)], steel, colour=.8, lit=False, both=True)
        for i in span(a, b):
            s.r.sections[i].light, s.r.sections[i].tint = .75, light
        c = s.r.sections[(a+b)//2].centre
        for dz in (-8000, 0, 8000):
            s.taken.append((c[0], c[2]+dz, 11000))
        board(s.model(a), -3000, 3000, 5000, 6500, -150, s.sign(label, '0d3446', YELLOW))

    # Submarine dock.
    habitat(157, 163, 'DRY DOCK', 7500, 11000, hull, (1.1, 1.05, .9))
    pool = surface(t)
    for side in (-1, 1):
        s.follow(158, 162, side, lambda k, i: [(1500, -200), (7000, -200)], pool, colour=.6, lit=False, both=True)
    sub(s.world(s.at(160.5, 7300, 600), 180), s, 1.5)
    lift = s.mover('MoonPool', s.at(160.5, -7300, -2500))
    sub(lift, s, 1.5)
    p = lift.place.copy()
    t.motion.keys(lift, [(0, p), (60, p), (150, p+V(0, 4200, 0)), (240, p+V(0, 4200, 0)), (330, p)])
    for i in (158, 160, 162):
        bulb(s.model(i), (0, 9500, 0), warm, 2200)

    # Aquarium: a great tank each side.
    s.skin(169, 173, high='air', roof='canopy')
    habitat(169, 173, 'AQUARIUM', 8000, 10000, t.texture('tank', mix(rgb('0b4a6a'), '48c8d8', np.linspace(1, 0, 64)[:, None]*np.ones(64)*.8 + noise(64, 64, 16, 1)*.2)), (.75, 1, 1.1))
    for k, side in enumerate((-1, 1)):
        r = s.mover('Ray%d' % k, s.at(171.5, side*7600, 4000))
        manta(r, .5)
        s.circle(r, 1300, 240, phase=k*100, reverse=bool(k))

    # Turbine hall.
    s.surface(180, 184, 'grate')
    habitat(180, 184, 'TURBINES', 7000, 10000, steel, (1.2, .95, .8))
    for k, i in enumerate((181, 183)):
        for side in (-1, 1):
            c = s.at(i+.5, side*7200, 3800)
            hoop(s.world(c, 90), 2700, 400, 1500, hull, 10)
            f = s.mover('Turbine%d%s' % (k, 'LR'[side > 0]), c)
            for b in range(5):
                a = b*2*math.pi/5
                d, e = V(0, math.cos(a), math.sin(a)), V(.35, -math.sin(a), math.cos(a))
                f.face([d*400-e*300, d*2900-e*700, d*2900+e*500, d*400+e*300], colour=rgb(YELLOW), both=True)
            t.motion.spin(f, 'x', 30*side)

    # ---- hydrothermal vents before the trench ----
    for k, i in enumerate(range(186, 202, 2)):
        side = 1 if k % 2 else -1
        m = s.spot(i, side, rng.uniform(3500, 6000), 2600)
        if m:
            h = rng.uniform(4000, 8000)
            crag(m, 1600, h, rock, rng, 6, ((1.3, -.3), (.7, .5), (.4, 1)), .3)
            bulb(m, (0, h, 0), vent, 2200)
            card(m, (0, h, 0), 2200, 8800, fizz, glow=True)
            t.light.lamp(m.to((-side*2500, 3000, 0)), (1.6, .6, .2), 7000)
    tube(192, 197)

    # ---- the current over the trench ----
    flow = s.glow('flow', '40e8ff', 1.8, (3, '1-0-'))
    for k, f in enumerate(np.linspace(.15, .85, 6)):
        s.marker(T.LEAP, f, (.3, .95, 1) if k % 2 else (.2, .6, 1), flow)
    for k in range(10):
        p, _ = T.crossing(s.r, T.LEAP, .1+.08*k)
        side = 1 if k % 2 else -1
        q = p+V(side*rng.uniform(9000, 18000), rng.uniform(-9000, 6000), 0)
        if k % 3 == 0:
            j = s.mover('Drift%d' % k, q)
            jelly(j, pink, 2200)
            t.motion.keys(j, [(0, q), (120, q+V(0, 4000, 0)), (240, q)], phase=k*20)
        else:
            jelly(s.world(q), pink, rng.uniform(1200, 2400))
    for k, side in enumerate((-1, 1)):
        p, _ = T.crossing(s.r, T.LEAP, .5)
        w = s.mover('Leviathan' if k == 0 else 'Escort', p)
        (whale(w, skin, 1.3) if k == 0 else manta(w, 1.6))
        # The whale sounds along the trench; the ray glides over it.
        y0, x0 = (-11000, -14000) if k == 0 else (11000, 12000)
        t.motion.keys(w, [(0, p+V(x0-20000, y0, 22000), (150, 0, 0)),
                          (100, p+V(x0, y0+2000, 0), (160, 0, 10)),
                          (220, p+V(x0-30000 if k == 0 else x0+30000, y0+(0 if k == 0 else 8000), -26000 if k else -8000), (200 if k == 0 else 120, 0, 0))],
                      trigger=192, lap=k+1)

    # ---- kelp and the second reef ----
    tube(210, 216)
    for i in range(209, 234):
        for side in (-1, 1):
            m = s.spot(i, side, rng.uniform(3500, 10000), 2800)
            if m:
                if rng.random() < .6:
                    card(m, (0, -500, 0), 4500, rng.uniform(8000, 15000), weed)
                else:
                    crag(m, 2200, rng.uniform(1500, 3500), coral, rng, 6, ((1, -.3), (.9, .5), (.5, 1)), .3)
    for i in (218, 226):
        rays(i, -1)

    # ---- round the central habitat ----
    dome(on(0, -166000, 1500), 12000, 11000)
    for a in range(5):
        d = V(math.cos(a*1.2566+.3), 0, math.sin(a*1.2566+.3))
        q = V(0, 0, -166000)+d*17500
        dome(on(q[0], q[2]), 3200)
        s.world((0, 0, 0)).tube([on(q[0], q[2], 800), on(d[0]*11000, -166000+d[2]*11000, 1800)], 800, 6, hull)
    tube(240, 247)
    for i in range(234, 262, 2):
        m = s.spot(i, 1, rng.uniform(5000, 9000), 4200)
        if m:
            crag(m, 3000, rng.uniform(3000, 9000), rock if i % 4 else coral, rng, 6, ((1.2, -.3), (.8, .6), (.4, 1)), .3, cap=coral)
    for k in range(2):
        b = s.mover('Survey%d' % k, (0, 24000+3000*k, -166000))
        sub(b, s, 1.6)
        s.circle(b, 16000+5000*k, 800, phase=300*k, bank=5, reverse=bool(k))
    r = s.mover('Manta', s.at(150, 0, 9000))
    manta(r, 1.5)
    s.circle(r, 14000, 600)
    school(s, 'School3', s.at(245, -12000, 7000), 6000, 450)
    s.scatter(40, (-75000, -5000, 10000, 215000), 2800, lambda m, k: card(m, (0, -500, 0), 5000, rng.uniform(9000, 16000), weed))
    s.scatter(14, (-80000, 80000, -240000, 220000), 9000,
              lambda m, k: crag(m, 6000, rng.uniform(12000, 26000), rock, rng, 7, ((1.3, -.2), (.8, .4), (.5, .8), (.25, 1)), .3, around=7000))

    t.menu_landmarks = miniature
    t.opening_view = (250, 300, 9000)
    return s.finish()


def school(s, name, at, r, period, reverse=False):
    m = s.mover(name, at)
    for _ in range(26):
        x, y, z = s.rng.normal(0, 1300), s.rng.normal(0, 700), s.rng.normal(0, 2200)
        c = (1, .75, .3) if s.rng.random() < .7 else (.6, .9, 1)
        m.face([(x, y, z+350), (x, y+160, z), (x, y, z-300), (x, y-160, z)], colour=c, both=True, lit=False)
        m.face([(x, y, z-300), (x, y+170, z-500), (x, y-170, z-500)], colour=c, both=True, lit=False)
    s.circle(m, r, period, bank=0, reverse=reverse)


def wreck(s, at, heading):
    rust = s.t.texture('rust', tint(material(109), '7a5a48', .7))
    s.taken.append((at[0], at[2], 14000))
    m = s.world(at, heading, roll=18, pitch=6)
    secs = [(-14000, 2500), (-9000, 4200), (4000, 4400), (11000, 3000), (15000, 300)]
    m.face([(-2500, 4000, -14000), (2500, 4000, -14000), (1500, -2500, -14000), (-1500, -2500, -14000)], rust, both=True)
    for (z0, w0), (z1, w1) in zip(secs, secs[1:]):
        for sd in (-1, 1):
            m.face([(sd*w0, 4000, z0), (sd*w1, 4000, z1), (sd*w1*.6, -2500, z1), (sd*w0*.6, -2500, z0)], rust, both=True, split=5000)
        m.face([(-w1, 4000, z1), (w1, 4000, z1), (w0, 4000, z0), (-w0, 4000, z0)], rust, both=True, colour=.8)
    m.box(-2800, 2800, 4000, 8000, -9000, -3000, rust)
    m.box(-2000, 2000, 8000, 10000, -7500, -4500, rust, taper=.9)
    m.tube([(0, 9500, -6000), (0, 13500, -6800)], 1100, 8, rust)
    strut(m, (0, 4000, 6000), (1500, 15000, 7000), 400, rust)
    strut(m, (-2500, 12000, 6700), (4500, 12600, 6700), 300, rust)


def miniature(m, road, project):
    gold, aqua, deep, rose = map(rgb, ('ffc21a', '5ff0e0', '2a6f9a', 'f07aa0'))
    m.move(project(V(0, 0, -166000)))
    m.lathe([(50, -20), (50, 10), (38, 45), (0, 62)], 8, colour=[gold, aqua, deep])
    m.move(project(V(-11000, 40000, 236000)))
    m.lathe([(22, -90), (18, 0), (24, 10), (0, 40)], 6, colour=[deep, gold, aqua])
    for at, side in ((30, 1), (150, 1), (220, 1)):
        m.move(project(road.point(road.s(at), side*14000)))
        m.lathe([(22, -30), (14, 30), (0, 70)], 5, colour=[deep, rose])
