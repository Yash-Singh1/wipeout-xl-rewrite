"""Kobe Pier 7. Container terminal, open water, cable-stayed bridge and
the service ramp beneath the waterfront offices."""
import numpy as np
from kit import place, strut
from kit.paint import halo, mix, noise, rgb
from ._race import Stage


def make():
    s = Stage(2)
    t = s.t
    glass, cargo, concrete, iron = [s.tex(i) for i in range(8, 12)]
    blue = t.texture('sea', mix(rgb('090f18'), '38527c', noise(64, 64, 8, 7, stretch=(4, .5))**2))
    light = t.texture('sodium', halo(32, 'ff8726', power=2.8), kind='glow')
    beacon = t.texture('beacon', halo(32, 'ff2611', power=2.1), kind='glow', own=True)
    t.motion.flash(beacon, 11, '1-0000')
    place.ground(t, 'port', lambda x, z: -4200, blue, cell=12400, around=26000, light=False)
    s.deck(concrete, 1200)

    def bulb(m, x, y, z, tex=light, r=1080):
        m.face([(x-r, y+r, z), (x+r, y+r, z), (x+r, y-r, z), (x-r, y-r, z)],
               tex, both=True, lit=False, glow=True)

    # The computer models the light on the road when writing the file.
    # Light the outside of the quay before the road takes its right angles.
    for a, b, side in [(22, 1.4, 1), (1.5, 4, -1), (4.1, 6, 1), (8.8, 12, -1), (12, 14, 1), (17, 19, -1), (21.4, 22, 1)]:
        for at in s.row(a, b, 9600):
            m = s.model(at, side*2530, radius=320)
            if m is None:
                continue
            m.box(-78, 78, -620, 3540, -78, 78, iron, sides='lrfbu')
            m.box(min(-side*1190, 0)-100, max(-side*1190, 0)+100, 3540, 3740, -178, 178, concrete)
            # The lens remains visible edge-on when the glow card vanishes.
            x = -side*1080
            m.box(x-132,x+132,3400,3540,-138,138,colour=(1,.78,.46),sides='lrfbu',lit=False)
            bulb(m, x, 3440, -210)
            t.light.lamp(m.to((-side*1080, 3380, 0)), (2.9, 1.55, .6), 9600)
    # Warehouse roofs stop short of the bridge to open a sightline to the pylons.
    for a, b, side in [(22.3, 2.3, -1), (2.3, 3.26, 1), (5.5, 7.7, -1), (12, 14, -1), (17.4, 19, 1), (20.5, 22.45, -1)]:
        for i, at in enumerate(s.row(a, b, 8100)):
            m = s.model(at, side*(10000+2400*(i % 3)), -2000, 4350)
            if not m:
                continue
            h = s.rng.integers(2, 7)*3360
            m.box(-3440, 3440, -9600, 2110, -3310, 3310, concrete)
            m.box(-3180, 3180, 2100, h, -3080, 3080, glass, tile=(5200, 4660), lit=False, colour=(.67, .73, .84))
            m.box(-2020, 2020, h, h+1460, -1900, 1900, concrete)
            if i % 2 == 0:
                m.box(-90, 90, h+1460, h+4310, -90, 90, iron, sides='lrfbt')
                bulb(m, 0, h+4330, 0, beacon)
    # Low container stacks open on the inside of a bend. Alternating paint
    # lets the eye estimate closing speed even in the deep shade.
    for a, b, side in [(1.15, 2.98, -1), (3.6, 6.4, 1), (5.3, 6.47, -1),
                       (8.65, 10, 1), (9, 11.6, -1), (12.18, 14.2, 1), (18, 19.4, 1), (21.6, 23.2, 1)]:
        for at in s.row(a, b, 5440):
            # Leave the inside of the first quay corner clear.
            m = s.model(at, 4670*side, -430, 3190 if 3.55 < at < 4.45 else 2260)
            if m:
                m.box(-1820, 1820, -5800, 0, -2680, 2680, concrete)
                for k in range(s.rng.integers(1, 5)):
                    colour = [(1.52, 1, .8), (.55, 1.27, 1.65), (1.8, 1.77, 1.39)][s.rng.integers(3)]
                    m.box(-1340, 1340, k*1840, k*1840+1825, -2620, 2620, cargo, colour=colour)
    # A short elevated commuter train crosses the straight before the
    # hook. Run the ends of the guideway into stations behind the sheds.
    crossing = 3.63
    m = s.model(crossing)
    m.box(-26700, 26700, 4100, 5060, -940, 940, concrete, tile=3700)
    for side in (-1, 1):
        x = side*7300
        m.box(x-610, x+610, -5400, 4100, -910, 910, concrete)
        strut(m, (x, 1900, 0), (x*.55, 4200, 0), 670, iron)
        station = s.model(crossing)
        x = side*25400
        station.box(x-7200, x+7200, -5960, 4490, -3830, 3830, concrete, tile=4060)
        for z in (-2600, 2600):
            station.box(x-7200, x+7200, 4490, 7580, z-1120, z+1120, concrete, tile=3690)
        station.box(x-7300, x+7300, 7580, 10800, -3830, 3830, glass, tile=3690, lit=False)
    train = s.model(crossing, 0, 5130, moving=True)
    train.name = 'PierExpress'
    for x in (-6440, 0, 6440):
        train.box(x-3150, x+3150, 0, 1850, -910, 910, concrete, colour=1.53)
        train.box(x-3080, x+3080, 340, 560, -960, 960, colour=(.08,.65,.75), lit=False)
        for dx in range(-2400, 2401, 1200):
            train.box(x+dx-510, x+dx+510, 760, 1490, -940, 940, colour=(1,.82,.52), lit=False)
        train.box(x-1440, x+1440, 1850, 2100, -510, 510, iron)
    t.motion.keys(train, [(0, train.to((-40900,0,0))), (154, train.to((40900,0,0)))],
                  smooth=False, trigger=2.38)
    s.shade(crossing, .38, 2)
    # A loading gantry's trolley transfers a suspended box from ship to quay.
    for i, at in enumerate([.41, 8.96, 9.64, 10.45, 11.56, 19.68]):
        m = s.model(at)
        for x in (-8660 if at == 19.68 else -4300, 4300):
            for z in (-1520, 1520):
                strut(m, (x, -5440, z), (x*.85, 9330, z*.62), 655, iron, colour=(1.9, 1.25, 1.15))
        m.box(-8750, 20400, 8650, 10040, -1170, 1170, iron, tile=3060, colour=1.55)
        m.box(-7360, -2660, 7460, 9510, -2130, 2130, cargo)
        m.box(-6700, -3000, 7830, 8590, -2170, -2140, glass, lit=False)
        strut(m, (2620, 9880, 0), (-1870, 18500, 0), 640, iron, colour=1.65)
        for x,z in [(-8380,0), (19300,-185), (13600,185)]:
            strut(m, (x, 9840, z), (-1870, 18400, z), 125, concrete, colour=1.55)
        bulb(m, -1870, 18580, 0, beacon, 1420)
        bulb(m, 1300, 8520, -550, light, 1830)
        if i in (0, 2, 4):
            box = s.model(at, 0, 5900, moving=True)
            box.name = 'CraneLift%d' % (i+1)
            box.box(-2450, 2450, -970, 970, -890, 890, cargo, colour=1.7)
            for x in (-2010, 2010):
                box.box(x-54, x+54, 950, 3020, -54, 54, concrete)
            t.motion.keys(box, [(0, box.to((-3600, 0, 0))), (135, box.to((14900, 0, 0))),
                                (280, box.to((-3600, 0, 0)))], phase=i*25)
        s.shade(at, .53)
    # Paired A frames high over the bay. The stays land successively closer
    # to the tower so that the spacing tightens visually towards the crest.
    for at in (16.26, 16.72):
        m = s.model(at)
        for side in (-1, 1):
            x = side*3980
            strut(m, (x*1.42, -19300, 0), (x, 8100, 0), 1050, concrete, colour=1.5)
            strut(m, (x, 8100, 0), (side*960, 18900, 0), 920, concrete, colour=1.5)
            for sign in (-1, 1):
                for j in range(6):
                    # The anchor is on the curved deck. A straight fan would
                    # run through the racing line on the offset spans.
                    d = s.r.s(at) + sign*(12600-1610*j)
                    anchor = s.r.point(d, side*3650, -280)
                    strut(m, (side*(890+265*j), 18300-926*j, 0),
                          m.matrix.T @ (anchor-m.place), 95, colour=(.79, .74, .62), lit=False)
            bulb(m, side*940, 19000, 0, beacon)
        m.box(-3800, 3800, 7460, 8310, -630, 630, concrete)
        t.light.lamp(m.to((0, 3880, 0)), (.68, .85, 1.8), 10500)
    for side in (-1, 1):
        s.beacons(15.62, 17, 4800, 1140, side, 'eee2b2')
    # Two foil boats race up the channel and split at the bridge.
    # The white wake fans out behind each hull, down at sea level.
    for i, side in enumerate((-1, 1)):
        boat = s.model(16.53, up=-13500, moving=True)
        boat.name = 'Hydrofoil%d' % (i+1)
        paint = (.98,.24,.11) if i else (.12,.79,.93)
        boat.tube([(0,780,-3400),(0,790,900),(0,1040,3900)], [720,870,90], 6, concrete, ends=True)
        boat.box(-600,600,1300,2050,-1500,690,glass,taper=.58,lit=False)
        for sign in (-1,1):
            x = sign*980
            boat.box(x-185,x+185,-210,860,-1990,740,colour=paint,lit=False)
            boat.face([(x,12,-1300),(x*3,12,-9180),(x*.65,12,-6910)],
                      colour=(.39,.67,.86),lit=False,both=True,glow=True)
            bulb(boat,x,810,-1920,beacon,670)
        path = [(0, 20900, -33600), (52, 12200, -10400), (88, 9500, 3800),
                (122, 15600, 18500), (186, 40100, 44800)]
        keys = []
        for f,x,z in path:
            px,_,pz = boat.to((side*x,0,z))
            keys.append((f+i*12,(px,-4170,pz)))
        t.motion.keys(boat,keys,trigger=15.85)
    # Harbour festival. Burst over the water beyond the second tower,
    # in the gap between the stays as the track dives off the crest.
    for lap, hand, ink in [(1,-1,'ff9f3c'), (2,1,'54dfff')]:
        star = t.texture('burst%d' % lap,halo(32,ink,power=1.6,core=.23),kind='glow')
        for j in range(16):
            spark = s.model(16.91, hand*9600, 15400, moving=True)
            spark.name = 'Salute%d_%02d' % (lap,j+1)
            angle = j*np.pi/8
            dx,dy = np.cos(angle),np.sin(angle)
            # A short tapered tail and a small additive core.
            spark.face([(-dy*155,dx*155,0),(dy*155,-dx*155,0),(-dx*1970,-dy*1970,0)],
                       colour=rgb(ink),both=True,lit=False,glow=True)
            bulb(spark,0,0,0,star,745)
            reach = 9600 if j%2 else 6900
            keys = []
            for frame,u in [(0,0),(10,.45),(26,.81),(47,1),(56+j%7,1.07)]:
                keys.append((frame, spark.to((dx*reach*u, dy*reach*u-frame*frame*.95, 2400*np.sin(angle*3)*u))))
            t.motion.keys(spark,keys,trigger=16.32,lap=lap)
    t.opening_view = (16, 146, 8400)
    return t
