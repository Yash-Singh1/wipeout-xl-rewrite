"""Isfjorden. Polar night on Svalbard: out of the mining town under the
aurora, up beside the coal ropeway to the observatory on the glacier,
down its face, through the seed vault and over the frozen fjord."""
import math
import numpy as np
from kit import strut, V
from kit.paint import canvas, grain, mix, noise, rgb, written
from . import _terminal as T
from ._terminal import Site, board, bulb, card, crag, hoop, material, repeat, span, tint

RED, ICE, GREEN = 'e8352c', 'e6f2ff', '5dffa8'


def tiles(s):
    t = s.t
    planks = repeat(material(14, 128, 64), 2)
    T.wall(t, 'rail', T.rail(planks*.9, 'f2c230', ICE))
    s.skin(0, 268, low='rail')
    T.wall(t, 'guide', T.guide(planks, 'ffd23a'))
    T.wall(t, 'icerail', T.rail(repeat(material(12, 128, 64), 2), RED, ICE, foot=False))
    name = mix(canvas(384, 128, '1a2238'), ICE, written(384, 128, 'SVALBARD', height=62, weight=1.2, slant=.15))
    name[:10] = rgb(RED); name[-10:] = rgb(GREEN)
    T.wall(t, 'name', grain(name, .05))
    # Snow sheds: timber slats with gaps.
    y, x = np.mgrid[:128, :384]
    wood = repeat(tint(material(14, 128), '6a5446', .8), 3)
    T.wall(t, 'slats', wood, ((y % 32) < 20) | ((x % 128) < 14))
    y, x = np.mgrid[:128, :128]
    roof = tint(material(14, 128), '5a4a40', .8)
    roof[40:88, 58:70] = rgb('ffcf80')
    roof[(y % 32) < 4] *= .4
    T.floor(t, 'shedroof', roof)
    T.wall(t, 'ice', repeat(material(12, 128), 3))
    T.wall(t, 'icetall', material(12, 128))
    T.floor(t, 'iceroof', material(12, 128)*.85)
    T.wall(t, 'module', repeat(material(15, 128), 3))
    # Seed shelves.
    shelf = canvas(128, 128, '20242c')
    rng = np.random.default_rng(5)
    for r in range(6):
        for c in range(8):
            shelf[r*21+4:r*21+17, c*16+2:c*16+14] = rgb(['c8ccd4', '8a94a8', 'd8b060', '6aa0c8'][rng.integers(4)])*rng.uniform(.6, 1)
    T.wall(t, 'shelves', grain(shelf, .08))
    ceil = tint(material(110, 128), '70788a', .8)
    ceil[24:104, 60:68] = rgb('cfe8ff')
    T.floor(t, 'strip', ceil)
    frame, a = T.glazing(384, 128, 'd8dee8', panes=3, bar=14, edge=10, accent=RED)
    T.wall(t, 'glass', frame, a)
    # Packed snow across the road on the glacier.
    y, x = np.mgrid[:256, :128]
    snow = repeat(material(13, 128)*.72, 1, 2)
    snow = mix(snow, '4a5068', np.exp(-((x-70)/18.)**2)*.5)
    snow = mix(snow, RED, (x < 12) & ((y % 64) < 40))
    T.floor(t, 'snowroad', snow)


def windows(t):
    p = tint(material(14), 'b03a2c', .5)
    for x in (8, 28, 48):
        p[22:40, x:x+10] = rgb('e8e8e8')
        p[24:38, x+2:x+8] = rgb('ffc860')
        p[30:31, x+2:x+8] = rgb('e8e8e8')
    return t.texture('windows', p)


def cabin(m, s, w=2200, d=3000, h=2600, colour=1.):
    m.box(-w, w, -1500, 600, -d, d, s.timber, sides='lrfb')
    for side in (-1, 1):
        x = side*w
        m.face([(x, h, -d*side), (x, h, d*side), (x, 600, d*side), (x, 600, -d*side)], s.windows, colour=colour, lit=False)
        z = side*d
        m.face([(w*side, h, z), (-w*side, h, z), (-w*side, 600, z), (w*side, 600, z)], s.windows, colour=colour, lit=False)
        m.face([(0, h+1800, z), (w*side, h, z), (-w*side, h, z)], s.planks, both=True)
        m.face([(0, h+1900, -d-300), (0, h+1900, d+300), (side*(w+400), h-200, d+300), (side*(w+400), h-200, -d-300)],
               s.snow, both=True)


def module(m, s, n=2, legs=1500):
    """Stilted research modules in a row along z."""
    for k in range(n):
        z = (k-(n-1)/2)*4200
        m.box(-1600, 1600, legs, legs+2600, z-1900, z+1900, s.tex(15), top=s.snow)
        for x in (-1300, 1300):
            for dz in (-1500, 1500):
                m.box(x-120, x+120, -2500, legs, z+dz-120, z+dz+120, s.steel, sides='lrfb')
    bulb(m, (0, legs+3200, 0), s.warm, 1200)


def snowcat(m, s):
    m.box(-700, 700, 500, 1500, -1300, 1300, colour=rgb('e8641c'))
    m.box(-600, 600, 1500, 2200, -300, 1000, colour=(.15, .2, .28), taper=.85)
    for x in (-800, 800):
        m.box(x-250, x+250, 0, 700, -1500, 1500, colour=(.1, .1, .12))
    bulb(m, (0, 1100, 1500), s.cold, 900, cross=False)


def make():
    s = Site(2, plates=0, drift='dfe8f4')
    t, rng = s.t, s.rng
    t.weather = 2
    T.horizon(t, 2, -16, 34, roll=420, gain=(1.1, 1.1, 1.15), below='3a4668')
    tiles(s)
    ice, s.snow, s.planks = s.tex(12, 96), s.tex(13, 96), s.tex(14)
    s.windows = windows(t)
    s.timber = t.texture('timber', tint(material(14), '4e4038', .9))
    s.steel = steel = t.texture('steel', tint(material(101), '6a7080', .8))
    concrete = t.texture('concrete', tint(material(110), '9098a8', .8))
    basalt = t.texture('basalt', material(112, 96)*1.2)
    radome = t.texture('radome', tint(material(100), 'e8ecf4', .9, .6))
    s.warm = warm = s.glow('warm', 'ffa848')
    s.cold = cold = s.glow('cold', 'a8d8ff')
    red = s.glow('red', 'ff2a20', 2.1, (12, '1-00'))
    green = s.glow('green', '40ffa0', 2.2)
    y, x = np.mgrid[:64, :32]
    beam = t.texture('beam', (np.clip(1-abs(x-15.5)/(3+12*(1-y/63)), 0, 1)**.8*(y/63)**.8)[..., None]*rgb('9fd0ff')*.6, kind='glow')

    s.relief = 1.6
    s.terrain(s.snow, ice, colour=(.95, 1, 1.1))
    s.deck(s.timber, 800, piers=s.timber, every=2, pier=400)

    def on(x, z, up=0):
        return (x, s.floor_at(x, z)+up, z)

    def lamps(a, b, every=3, sides=(-1, 1), tex=warm, light=(1.5, .95, .5)):
        for k, i in enumerate(span(a, b)[::every]):
            side = sides[k % len(sides)]
            m = s.model(i, side*(s.reach(i)+700))
            m.box(-90, 90, -1500, 3600, -90, 90, steel, sides='lrfb')
            m.box(min(0, -side*1300), max(0, -side*1300), 3500, 3650, -80, 80, steel)
            bulb(m, (-side*1200, 3350, 0), tex, 1000)
            t.light.lamp(m.to((-side*1500, 2500, 0)), light, 8000)

    # ---- the mining town ----
    for i in span(263, 9)[::4]:
        s.skin(i, i, high='name', sides=(-1,))
        s.hoarding(i, -1, s.timber)
    s.gate(T.START, s.timber, s.sign('ISFJORDEN', '1a2238', ICE), lamp=warm)
    lamps(262, 36, 3)
    paints = [1., (1.1, 1.5, .9), (.6, 1.3, 2.), (1.2, 1.9, 1.2)]
    for k, i in enumerate(span(258, 36)[::2]):
        for side in (-1, 1):
            if (k + (side > 0)) % 3 == 2:
                continue
            m = s.spot(i, side, 5500+rng.uniform(0, 5000), 3600)
            if m:
                cabin(m, s, rng.uniform(1800, 2600), rng.uniform(2400, 3400), rng.uniform(2400, 3600), paints[(k+(side > 0)) % 4])

    # The old mine's headframe above the town.
    m = s.world(on(52000, -120000))
    s.taken.append((52000, -120000, 7000))
    for dx in (-1, 1):
        for dz in (-1, 1):
            strut(m, (dx*3500, -2000, dz*3500), (dx*1500, 16000, dz*1500), 600, s.timber)
    m.box(-2200, 2200, 16000, 20000, -2200, 2200, s.planks, top=s.snow)
    strut(m, (0, 15000, 0), (0, 0, -14000), (2500, 2000), s.timber, tile=4000)
    wheel = s.mover('HeadWheel', m.to((0, 22000, 0)))
    hoop(wheel, 2200, 400, 400, steel, 12)
    for a in range(3):
        d = V(math.cos(a*1.047), math.sin(a*1.047), 0)*2300
        strut(wheel, -d, d, 200+20*a, steel)
    t.motion.spin(wheel, 'z', 200)
    bulb(s.world(on(52000, -120000)), (0, 25500, 0), red, 1500)

    # ---- snow shed ----
    s.tunnel(38, 47, 'slats', 'shedroof', .6, (1.2, 1, .8), 2, .95)
    s.ribs(range(38, 49), s.timber, 350, 150)
    s.follow(38, 47, 1, lambda k, i: [(-2600, 2300), (900, 1900)], s.snow, both=True, level=False)
    s.follow(38, 47, -1, lambda k, i: [(-2600, 2300), (900, 1900)], s.snow, both=True, level=False)
    s.portal(38, s.timber, 800)

    # ---- the ropeway up the mountain ----
    s.skin(49, 136, low='icerail')
    s.bank(50, 64, -1, basalt, s.snow, 2400, 8000, 12000)
    s.bank(67, 79, 1, basalt, s.snow, 2400, 9000, 12000)
    towers = [V(40000, 0, 20000+k*26000) for k in range(6)]
    towers = [V(p[0]+(6000 if k % 2 else 0), s.floor_at(p[0], p[2]), p[2]) for k, p in enumerate(towers)]
    for p in towers:
        s.taken.append((p[0], p[2], 3000))
        m = s.world(p)
        for dx in (-1, 1):
            for dz in (-1, 1):
                strut(m, (dx*1800, -1500, dz*1800), (dx*400, 9000, dz*400), 350, s.timber)
        m.box(-2600, 2600, 9000, 9600, -500, 500, s.timber)
        m.box(-900, 900, 9600, 11000, -900, 900, s.planks, top=s.snow)
        bulb(m, (0, 11600, 0), red, 1000)
    for k, (p, q) in enumerate(zip(towers, towers[1:])):
        for side in (-1, 1):
            A, B = p+V(side*2300, 9000, 0), q+V(side*2300, 9000, 0)
            strut(s.world((0, 0, 0)), A, B, 90, colour=(.1, .1, .12), lit=False)
            if side < 0:
                A, B = B, A
            for j in range(2):
                c = s.mover('Kibble%d%d%d' % (k, side > 0, j), A)
                c.box(-500, 500, -1900, -900, -700, 700, colour=rgb('b8452c'), taper=1.2)
                c.box(-50, 50, -900, 0, -50, 50, colour=(.1, .1, .1))
                t.motion.keys(c, [(0, A), (400, B)], smooth=False, phase=j*200+k*70)
    for i in (56, 60, 72, 76):
        m = s.model(i)
        w = s.reach(i)+1800
        m.tube([(w*math.cos(a), -2500+8000*math.sin(a), 300*math.sin(3*a)) for a in np.linspace(0, math.pi, 9)],
               [1400, 1200, 1000, 850, 800, 850, 1000, 1200, 1400], 6, ice, around=2, up=(0, 0, 1))
    lamps(50, 79, 4, tex=cold, light=(.6, .9, 1.4))

    # ---- ice cave ----
    s.tunnel(80, 90, 'ice', 'iceroof', .55, (.7, .95, 1.2), 3, .85)
    s.vault(80, 90, [(1800, -3000), (2600, 2500), (1000, 5000), (0, 6000)], [ice, ice, s.snow], 1., lit=True, rough=600, ends=ice)

    # ---- glacier hall and observatory approach ----
    s.surface(91, 98, 'snowroad')
    s.tunnel(99, 108, 'icetall', 'iceroof', .55, (.75, .95, 1.15), 2, .85)
    s.vault(99, 108, [(1800, -3000), (2600, 3500), (1000, 6500), (0, 7500)], [ice, ice, s.snow], 1., lit=True, rough=600, ends=ice)
    s.surface(109, 120, 'snowroad')
    for i in range(109, 121):
        for side in (-1, 1):
            m = s.model(i, side*(s.reach(i)+500))
            m.box(-60, 60, -800, 2200, -60, 60, colour=rgb(RED), sides='lrfb', lit=False)
            if i % 2:
                bulb(m, (0, 2300, 0), green, 600, cross=False)

    # ---- summit observatory ----
    s.skin(121, 132, high='glass', sides=(1,))
    s.skin(164, 168, high=['module', 'glass'], roof='strip')
    s.skin(174, 179, high=['glass', 'module'])
    for i in (164, 166, 168):
        s.shell(i, i, s.tex(15), 250)
    s.ribs([*range(164, 170), *range(174, 181)], steel, 260, 300)
    s.ribs(range(122, 133, 2), steel, 300, 300)
    c = V(-11000, 41000, 236000)
    m = s.world(c)
    m.lathe([(9500, -46000), (8500, -28000), (7500, -12000), (7000, 0), (0, 0)], 9, [ice, ice, ice, s.snow], around=6)
    m.lathe([(4200, 0), (4200, 5000)], 12, s.tex(15), around=6)
    dome = s.mover('Observatory', c+V(0, 5000, 0))
    prof = [(4400*math.cos(a), 4400*math.sin(a)) for a in np.linspace(0, math.pi/2, 6)]
    prof[-1] = (0, 4400)
    dome.lathe(prof, 12, radome, around=6, start=15, sweep=330)
    dome.lathe([(r*.97, h*.97) for r, h in prof], 2, None, colour=(.05, .05, .1), start=-15, sweep=30, lit=False)
    strut(dome, (0, 1500, 0), (0, 4800, 4200), 1100, steel)
    t.motion.spin(dome, 'y', 1200)
    for k, a in enumerate((.5, 2.6, 4.4)):
        q = c+V(5600*math.cos(a)*1.0, 0, 5600*math.sin(a))
        r = s.world(q)
        r.lathe([(300, 0), (300, 1500)], 6, steel)
        r.lathe([(1300*math.sin(b)+1, 2600-1300*math.cos(b)) for b in np.linspace(.4, 3.1, 6)], 8, radome)

    # ---- down the glacier face ----
    s.cliff(ice, 1.15)
    for f in (.3, .45, .6):
        s.marker(T.DROP, f, (.35, 1, .65), green, 4300)
    for k in range(8):
        side = 1 if k % 2 else -1
        x = -28500+side*(9000+2500*(k//2))
        z = 226000-1500*(k//2)
        crag(s.world(on(x, z)), 2500, 9000+3000*(k % 3), ice, rng, 5, ((1.2, -.2), (.8, .6), (.15, 1)), .3)

    # ---- the valley: seed vault, cold store, generator hall ----
    lamps(143, 156, 3, tex=cold, light=(.6, .9, 1.4))
    for k, i in enumerate((146, 151, 155)):
        m = s.spot(i, 1 if k % 2 else -1, 7000, 5000)
        if m:
            module(m, s, 2)

    def hall(a, b, label, w, h, wall, light, glowtex):
        shape = [(w, -1500), (w, h*.55), (w*.5, h), (0, h)]
        s.vault(a, b, shape, wall, lambda k, j: (.75, .65, .6)[j]+.1*(k % 2), ends=wall, ribs=steel, every=1, size=350)
        for side in (-1, 1):
            s.follow(a, b, side, lambda k, i: [(-300, -300), (w, -300)], concrete, colour=.7, lit=False, both=True)
        for i in span(a, b):
            s.r.sections[i].light, s.r.sections[i].tint = .75, light
        cc = s.r.sections[(a+b)//2].centre
        for dz in (-8000, 0, 8000):
            s.taken.append((cc[0], cc[2]+dz, 11000))
        board(s.model(a), -3000, 3000, 4800, 6300, -150, s.sign(label, '1a2238', ICE))
        for i in span(a, b)[1::2]:
            bulb(s.model(i), (0, h-1200, 0), glowtex, 1800)

    # The seed vault's lit wedge over its door.
    s.tunnel(157, 163, ['shelves', 'shelves', 'icetall'], 'strip', .6, (.8, .95, 1.15), 3, .9)
    s.vault(157, 163, [(3000, -3000), (3500, 4000), (1500, 8000), (0, 9500)], [basalt, s.snow, s.snow], 1., lit=True, rough=500, ends=concrete)
    prism = t.texture('prism', mix(rgb('30e0c0'), '4060ff', noise(64, 64, 8, 4, 1)) * (.6+.6*(noise(64, 64, 4, 9, 1) > .5))[..., None])
    m = s.model(157)
    w = s.reach(157)+300
    for side in (-1, 1):
        x0, x1 = sorted((side*w, side*(w+1500)))
        m.box(x0, x1, -2000, 4200, -5000, 500, concrete, sides='lrfbt')
    m.box(-w-1500, w+1500, 4200, 12000, -5100, 600, concrete)
    board(m, -w, w, 6500, 11500, -5150, prism, 1.3)
    board(m, -2400, 2400, 4600, 5800, -5150, s.sign('SEED VAULT', '1a2238', GREEN))
    t.light.lamp(m.to((0, 5000, -8000)), (.4, 1.3, 1.3), 12000)
    for i in (156, 160, 163):
        s.taken.append((s.at(i)[0], s.at(i)[2], 11000))

    hall(169, 173, 'COLD STORE', 7000, 9500, concrete, (.85, 1, 1.2), cold)
    for side in (-1, 1):
        for k in range(4):
            m = s.model(170+k*.8, side*7500, -300)
            for lvl in range(3):
                m.box(-1800, 1800, lvl*2200, lvl*2200+1700, -1100, 1100, s.tex(15) if (k+lvl) % 2 else steel, sides='lrfbt')
    crane = s.mover('StoreCrane', s.at(171.5, 0, 6500))
    crane.box(-1500, 1500, -600, 400, -800, 800, colour=rgb('f2c230'))
    crane.box(-900, 900, -2600, -1400, -700, 700, s.tex(15))
    for x in (-600, 600):
        crane.box(x-40, x+40, -1400, -600, -40, 40, colour=(.1, .1, .1))
    p = crane.place.copy()
    t.motion.keys(crane, [(0, p+V(-5000, 0, -3000)), (120, p+V(5000, 0, 3000)), (240, p+V(-5000, 0, -3000))])

    hall(180, 184, 'POWERHOUSE', 7000, 10000, s.tex(111), (1.25, .95, .75), warm)
    for side in (-1, 1):
        c0 = s.at(182.5, side*7300, 3200)
        g = s.mover('Dynamo%d' % (side > 0), c0)
        g.tube([(0, 0, -4500), (0, 0, 4500)], 2400, 8, steel, ends=True, around=2)
        for z in (-3000, 0, 3000):
            g.tube([(0, 0, z-300), (0, 0, z+300)], 2700, 8, None, colour=rgb('e8641c'))
        t.motion.spin(g, 'z', 90*side)
    for k in range(2):
        q = s.at(181+3*k, 16000)
        m = s.world(on(q[0], q[2]))
        m.lathe([(2200, -1000), (1500, 22000), (1700, 22500), (1700, 24000)], 8, [concrete, None, None], colour=[1, rgb(RED), (.9, .9, .9)])
        bulb(m, (0, 24800, 0), red, 1500)

    # ---- over the fjord ----
    s.surface(186, 201, 'snowroad')
    chase = [s.glow('chase%d' % k, '60ffb0', 2, (3, ''.join('1' if j == k else '0' for j in range(4)))) for k in range(4)]
    for k, i in enumerate(range(186, 204)):
        m = s.model(i)
        for side in (-1, 1):
            x = side*(s.reach(i)+500)
            m.box(x-70, x+70, -800, 1200, -70, 70, steel, sides='lrfb')
            bulb(m, (x, 1400, 0), chase[k % 4], 900)
    for f in (.2, .4, .6, .8):
        s.marker(T.LEAP, f, (.35, 1, .65), green)
    # Black water, floes and an icebreaker in the fjord.
    water = t.texture('water', mix(rgb('0c1a30'), '4a78a0', noise(64, 64, 8, 7, stretch=(4, .5))**2))
    m = s.world((0, 0, 0))
    for x in range(-84000, -4000, 10000):
        for z in range(-52000, -4000, 12000):
            m.face([(x, -9000, z+12000), (x+10000, -9000, z+12000), (x+10000, -9000, z), (x, -9000, z)], water, lit=False)
    for k in range(22):
        x, z = rng.uniform(-80000, -14000), rng.uniform(-48000, -8000)
        if abs(z+28000) < 6000:
            continue
        r = rng.uniform(1200, 3500)
        crag(s.world((x, -9300, z), rng.uniform(0, 360)), r, rng.uniform(500, 2500) if k % 4 else 7000, ice, rng, 6,
             ((1, 0), (.8, .7), (.5, 1)), .3, cap=s.snow)
    ship = s.mover('Icebreaker', (-62000, -9000, -28000))
    ship.move(ship.place, 90)
    secs = [(-12000, 2600), (-6000, 3400), (6000, 3400), (11000, 1800), (13500, 100)]
    for (z0, w0), (z1, w1) in zip(secs, secs[1:]):
        for sd in (-1, 1):
            ship.face([(sd*w0, 3000, z0), (sd*w1, 3000, z1), (sd*w1*.8, -500, z1), (sd*w0*.8, -500, z0)], colour=rgb('c8281e'), both=True)
            ship.face([(sd*(w0+40), 3000, z0), (sd*(w1+40), 3000, z1), (sd*(w1*.97+40), 2500, z1), (sd*(w0*.97+40), 2500, z0)], colour=(.95, .95, .95), both=True)
        ship.face([(-w1, 3000, z1), (w1, 3000, z1), (w0, 3000, z0), (-w0, 3000, z0)], s.snow, both=True)
    ship.face([(-2600, 3000, -12000), (2600, 3000, -12000), (2080, -500, -12000), (-2080, -500, -12000)], colour=rgb('c8281e'), both=True)
    ship.box(-2400, 2400, 3000, 6500, -3000, 5000, radome)
    ship.box(-2600, 2600, 6500, 8000, 1000, 4500, radome)
    ship.box(-2650, 2650, 7000, 7600, 1200, 4560, colour=(1, .8, .45), lit=False, sides='lrf')
    ship.box(-1000, 1000, 6500, 10000, -2500, 0, colour=rgb('c8281e'), taper=.8)
    bulb(ship, (0, 11000, 3000), cold, 2000)
    bulb(ship, (0, 3500, 13500), cold, 2500)
    p = ship.place.copy()
    t.motion.keys(ship, [(0, p), (150, p+V(16000, 0, 0)), (400, p+V(30000, 0, 0))], trigger=180, lap=1, wait=True)
    heli = s.mover('Rescue', (-28362, 16000, -28000))
    heli.tube([(0, 0, -4500), (0, 0, -1500), (0, 0, 1200), (0, -200, 2200)], [200, 900, 1000, 0], 6, None, colour=rgb('f06a1c'))
    heli.box(-4000, 4000, 1300, 1360, -200, 200, colour=(.15, .15, .18))
    heli.box(-200, 200, 1400, 1460, -4000, 4000, colour=(.15, .15, .18))
    card(heli, (0, -12000, 1500), 5000, 11500, beam, glow=True)
    bulb(heli, (0, -900, 0), red, 900)
    s.circle(heli, 14000, 500)

    # ---- research camp ----
    lamps(209, 233, 4)
    for k, i in enumerate(range(210, 233, 4)):
        m = s.spot(i, 1 if k % 2 else -1, 7500, 5500)
        if m:
            module(m, s, 2 + k % 2)
    for k in range(3):
        a, b = V(-48000-k*3000, 0, -80000), V(-50000-k*3000, 0, -150000)
        cat = s.mover('Snowcat%d' % k, on(a[0], a[2]))
        snowcat(cat, s)
        A, B = V(*on(a[0], a[2])), V(*on(b[0], b[2]))
        t.motion.keys(cat, [(0, A, (180, 0, 0)), (500, B, (180, 0, 0)), (501, B, (360, 0, 0)), (1000, A, (360, 0, 0))],
                      smooth=False, phase=k*330)

    # ---- the antenna field in the southern bend ----
    for k in range(19):
        ring = 0 if k == 0 else 1 if k < 7 else 2
        n, j = (1, 0) if k == 0 else (6, k-1) if k < 7 else (12, k-7)
        a = j*2*math.pi/n
        x, z = 7500*ring*math.cos(a), -166000+7500*ring*math.sin(a)
        m = s.world(on(x, z))
        s.taken.append((x, z, 2500))
        h = 16000 if k == 0 else 7000 if ring == 1 else 4500
        m.lathe([(500 if k else 1200, -1000), (150 if k else 300, h)], 4, steel)
        for lvl in (.5, .7, .9):
            r = (2200 if k else 5000)*(1.3-lvl)
            m.box(-r, r, h*lvl, h*lvl+150, -80, 80, steel, sides='fbtu')
            m.box(-80, 80, h*lvl+200, h*lvl+350, -r, r, steel, sides='lrtu')
        bulb(m, (0, h+300, 0), red if k % 2 == 0 else green, 1600 if k == 0 else 800)
    for i in range(236, 258, 4):
        m = s.spot(i, 1, 6000, 3600)
        if m:
            cabin(m, s, colour=paints[i % 4])
    lamps(236, 258, 4, sides=(1,))
    balloon = s.mover('Balloon', s.at(228, 12000, 2000))
    balloon.lathe([(1800*math.sin(b)+1, -2000*math.cos(b)) for b in np.linspace(.1, 3.1, 7)], 8, None, colour=(.95, .5, .2))
    balloon.box(-30, 30, -5000, -1900, -30, 30, colour=(.8, .8, .8))
    balloon.box(-300, 300, -5600, -5000, -300, 300, colour=(.9, .9, .9))
    bulb(balloon, (0, -5800, 0), red, 800)
    p = balloon.place.copy()
    t.motion.keys(balloon, [(0, p), (150, p+V(-6000, 14000, -8000)), (400, p+V(-20000, 50000, -20000))], trigger=212, lap=2, wait=True, earlier=True)

    # Seracs and nunataks.
    s.scatter(26, (-80000, 80000, 0, 225000), 4500,
              lambda m, k: crag(m, 2800, rng.uniform(4000, 11000), ice, rng, 5, ((1.2, -.3), (.8, .6), (.15, 1)), .3))
    s.scatter(12, (-84000, 84000, -240000, 290000), 14000,
              lambda m, k: crag(m, 10000, rng.uniform(14000, 28000), [basalt, basalt, s.snow], rng, 7,
                                ((1.2, -.2), (.8, .4), (.45, .75), (.1, 1)), .25, around=8000))

    t.menu_landmarks = miniature
    t.opening_view = (128, 200, 9000)
    return s.finish()


def miniature(m, road, project):
    ice, white, red, green = map(rgb, ('6aa8e0', 'eef4ff', 'e8352c', '5dffa8'))
    m.move(project(V(-11000, 41000, 236000)))
    m.lathe([(34, -90), (28, 0), (18, 0), (18, 20), (12, 36), (0, 40)], 7, colour=[ice, white, red, white, white])
    for k in range(5):
        a = k*1.2566
        m.move(project(V(9000*math.cos(a), 0, -166000+9000*math.sin(a))))
        m.box(-4, 4, -20, 60, -4, 4, colour=white)
        m.box(-14, 14, 44, 50, -3, 3, colour=green, lit=False)
    for at, side in ((60, -1), (150, 1), (190, 1)):
        m.move(project(road.point(road.s(at), side*15000)))
        m.lathe([(34, -30), (20, 30), (0, 80)], 5, colour=[ice, white])
