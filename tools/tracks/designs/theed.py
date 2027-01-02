"""Theed Falls. The racing line traces the course of the spillway
from the gardens to the river floor, then follows the viaduct home."""
import numpy as np
from kit import place, strut
from kit.paint import canvas, grain, mask, mix, noise, rgb
from ._race import Stage


def inscription():
    """Gold inlay on verdigris. Thorn, ehwaz, ehwaz, dagaz (TH-E-E-D)."""
    def letters(pen):
        pen.line([(35, 5), (35, 27)], 3)
        pen.line([(35, 8), (45, 16), (35, 24)], 2.5)
        for x in (50, 66):
            pen.line([(x, 26), (x, 7), (x+5, 15), (x+10, 7), (x+10, 26)], 2.5)
        pen.line([(82, 6), (82, 26), (94, 6), (94, 26), (82, 6)], 2.5)

    def border(pen):
        for y in (1, 30):
            pen.rect(0, y, 128, y+1)
        for x, step in [(0, 1), (128, -1)]:
            pen.ring(x+step*18, 16, 6, 1.5)
            pen.disc(x+step*18, 16, 2.5)
            for y in (5, 27):
                pen.line([(x,y), (x+step*17,y), (x+step*28,16)], 1.5)
            pen.line([(x,16), (x+step*12,16)], 2)

    base = mix(canvas(128, 32, '12443e'), 'dcac61', mask(128, 32, border))
    gold = mask(128, 32, letters)
    return grain(mix(mix(base, '925329', np.roll(gold, 1, axis=0)), 'ffecaf', gold), .075)


def water_surfaces(t):
    # Two crossing families of ripples. Break the sky reflection into
    # small facets, with just a few bright crests on each frame.
    y, x = np.mgrid[:96, :96] * (2*np.pi/96)
    bend = noise(96, 96, 21, 83, 4, (1.2, .72))
    ripple = noise(96, 96, 8, 12, 3, (1.4, .72))
    river = []
    for phase in np.arange(16)*2*np.pi/16:
        a = np.sin(2*x + 9*y + 7*bend + 2*ripple + phase)
        b = np.sin(5*x - 6*y + 5*ripple + 4*bend - phase)
        slope = .27*a + .23*b + .9*(ripple-.5)
        shade = mix(rgb('225466'), '65a7a6', np.clip(.4+.7*slope+.45*(bend-.5), 0, 1))
        river.append(mix(shade, 'd4ede0', np.clip((slope-.47)*2.8, 0, .82)))
    water = t.flipbook('river', river, 3)

    # Water in free fall. The picture meets itself top and bottom and is
    # laid along each fall at one scale. Broad surges and comets of white
    # water travel down it in short steps, so the eye can follow them.
    w, h, n = 64, 128, 32
    y, x = np.mgrid[:h, :w]
    body = noise(w, h, 16, 82, 3, (.6, 2.2))
    fine = noise(w, h, 8, 37, 2, (.4, 3.))
    surge = noise(w, h, 32, 55, 2, (1.3, .9))
    rng = np.random.default_rng(417)
    comets = np.zeros((h, w))
    for _ in range(22):
        cx, cy, r, tail = rng.uniform(0, w), rng.uniform(0, h), rng.uniform(1.8, 4.2), rng.uniform(18, 46)
        dx = (x-cx+w/2) % w - w/2
        dy = (cy-y+h/2) % h - h/2          # above the head
        along = np.where(dy < 0, np.exp(-(dy/4)**2), np.clip(1-dy/tail, 0, 1)**1.3)
        wide = r*(1-.5*np.clip(dy/tail, 0, 1))
        comets = np.maximum(comets, along*np.exp(-(dx/wide)**2)*rng.uniform(.65, 1))
    streams = []
    for frame in range(n):
        step = frame*h//n
        slow = np.roll(body, step, 0)
        fast = np.roll(fine, 2*step, 0)
        wave = np.roll(surge, step, 0)
        white = np.clip(.5 + 1.4*(slow-.5) + .8*(fast-.5) + .7*(wave-.5), 0, 1)
        face = mix(rgb('245c69'), 'b4e2da', white)
        streams.append(mix(face, 'fffef1', np.clip(np.roll(comets, step, 0)*1.3*(.55+.8*fast), 0, 1)))
    falls = t.flipbook('cascade', streams, 1)

    # Froth where the water lands: it churns in place, thickest at the foot.
    y, x = np.mgrid[:32, :64]
    churn = noise(64, 32, 8, 71, 3, (1, .8))
    boil = noise(64, 32, 6, 19, 2)
    depth = y/31.
    froth = []
    for frame in range(16):
        a = np.roll(churn, -frame*2, 0)*.6 + np.roll(boil, frame*4, 1)*.4
        edge = np.clip(np.minimum(x, 63-x)/8, 0, 1)
        froth.append(rgb('e8f6f0') * (edge*np.clip((a + depth*.9 - .8)*1.8, 0, 1))[..., None])
    froth = t.flipbook('froth', froth, 2, kind='glow')

    # Spray rises away from the impact. Small puffs grow and dissolve
    # independently so the edge never moves as a single rigid card.
    y, x = np.mgrid[:32, :64]
    rng = np.random.default_rng(602)
    drops = rng.random((45, 4))
    spray = []
    for frame in range(12):
        mist = np.zeros_like(x, float)
        for u, v, size, start in drops:
            age = (frame/12 + start) % 1
            r = 1 + (2+size*6)*age
            d = ((x-7-49*u)/r)**2 + ((y-30+(9+19*v)*age)/r)**2
            mist += np.exp(-d)*np.sin(np.pi*age)**2
        edge = np.sin(x*np.pi/63)**.55 * np.clip((31-y)/4, 0, 1)
        spray.append(rgb('b2dad8') * (edge*np.clip(mist*.72, 0, 1))[..., None])
    return water, falls, froth, t.flipbook('spray', spray, 2, kind='glow')


def pour(m, rows, falls, length=5200, start=0., flip=0, across=1):
    """A sheet of falling water through rows of (left, right, colour), the
    picture repeated every `length` units without a break at the bends."""
    v = start
    for (a, b, c), (aa, bb, cc) in zip(rows, rows[1:]):
        a, b, aa, bb = map(np.asarray, (a, b, aa, bb))
        run = np.linalg.norm((aa+bb-a-b)/2)/length
        cuts = [0, *[(k-v)/run for k in range(int(np.floor(v))+1, int(np.ceil(v+run)))], 1]
        at = lambda f: (a+(aa-a)*f, b+(bb-b)*f, c+(cc-c)*f)
        for f0, f1 in zip(cuts, cuts[1:]):
            if f1-f0 < 1e-4:
                continue
            base = np.floor(v+run*(f0+f1)/2)
            v0, v1 = np.clip([v+run*f0-base, v+run*f1-base], 0, 1)
            (l0, r0, c0), (l1, r1, c1) = at(f0), at(f1)
            for i in range(across):
                u0, u1 = i/across, (i+1)/across
                m.face([l0+(r0-l0)*u0, l0+(r0-l0)*u1, l1+(r1-l1)*u1, l1+(r1-l1)*u0], falls,
                       uv=[(flip,v0),(1-flip,v0),(1-flip,v1),(flip,v1)], colour=[c0,c0,c1,c1], both=True, lit=False)
        v += run


def churn(m, a, b, aa, bb, froth, out, reach=2200):
    """Froth over the foot of the sheet from a-b down to aa-bb."""
    a, b, aa, bb, out = map(np.asarray, (a, b, aa, bb, out))
    f = min(1, reach/np.linalg.norm(aa-a))
    m.face([aa+(a-aa)*f+out, bb+(b-bb)*f+out, bb+out, aa+out], froth, colour=.5, lit=False, glow=True, both=True)


def make():
    s = Stage(1)
    t = s.t
    arcade, copper, cliff, trees = [s.tex(i) for i in range(4, 8)]
    limestone = s.tex(10)
    water, falls, froth, foam = water_surfaces(t)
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
            # A broken, stepped headland seen head-on from the weir.
            if a == 6.15:
                h *= [.05, .32, .75, .6, .97, .84][min(j, 5)]
            x = 7300+2080*np.cos(j*.9)+1350*np.sin(j*.39)
            if a == 6.15:
                x += max(0, 4-j)*640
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
                m.name = 'Cascade%d' % (len(t.models)-1)
                bottom = -10100 - m.place[1]
                m.box(min(side*240, side*2680), max(side*240, side*2680),
                      bottom-350, h-110, -w-130, w+130, cliff, tile=6500, top=trees)
                m.box(-980, 980, -3210, -990, -w-220, w+220, cliff, taper=.9)

                # A rounded lip, a narrowing free fall, then a short run of
                # white water across the shelf.
                def drop(profile, flip, foot):
                    rows = [((-side*x,y,-w*r), (-side*x,y,w*r), c) for x,y,r,c in profile]
                    pour(m, rows, falls, start=(j*.37+flip*.5) % 1, flip=flip, across=2 if w > 2300 else 1)
                    churn(m, *rows[foot-1][:2], *rows[foot][:2], froth, (-side*60, 0, 0))

                drop([(-1450,h,1,.73), (-240,h,1,1), (10,h-120,.98,1.15),
                      (170,h-560,.94,1), (440,-700,.89,.95),
                      (620,-880,.97,1.05), (930,-900,1,1.05)], j%2, 4)
                drop([(930,-900,1,1.05), (1060,-1080,.97,1.1),
                      (1190,-1460,.91,.95), (1380,bottom-100,.84,.75)], 1-j%2, 3)
                spray = s.model(at, side*(4650+470*np.sin(j)-630), -910)
                spray.name = 'Spray%d' % len(t.models)
                for k, dz in enumerate(np.linspace(-.92*w, .92*w, 6)):
                    height = s.rng.integers(720, 1630)
                    span = .36*w
                    reach = 430 + height*.34
                    spray.face([(-side*reach, height, dz-span), (-side*reach, height, dz+span),
                                (0, 0, dz+span), (0, 0, dz-span)], foam,
                               uv=[(k%2,0),(1-k%2,0),(1-k%2,1),(k%2,1)],
                               colour=.35, lit=False, glow=True, both=True)
                # Low foam follows the waterline even where the road climbs.
                m.face([(-side*2890,bottom+120,-w*1.4), (-side*2890,bottom+120,w*1.4),
                        (-side*1230,bottom+50,w), (-side*1230,bottom+50,-w)],
                       foam, colour=.65, lit=False, glow=True, both=True)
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
        low = -10200 - m.place[1]
        x = 5450 + 1930*(6250-low)/26250
        pour(m, [((5450,6250,-1200), (5450,6250,1200), 1.05), ((x,low,-1200), (x,low,1200), .8)], falls, start=at*7 % 1)
        churn(m, (5450,6250,-1200), (5450,6250,1200), (x,low,-1200), (x,low,1200), froth, (60, 0, 0))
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
            banner = t.texture('inlay', inscription())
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
