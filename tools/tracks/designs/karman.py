"""Karman Line. In sunlight the station is white foil and copper. Across
the terminator it is a row of black silhouettes against the ocean."""
import numpy as np
from kit import sky, roads, V, unit, strut
from kit.layout import JUMP
from kit.paint import canvas, halo, letters, mask, noise, mix, rgb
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


def solar_wing(s):
    """Run down the centre spar. The two banks of hinged collectors
    open out in sequence, revealing the bottom of the compression."""
    t = s.t
    y, x = np.mgrid[:128, :128]
    plate = roads.surface('253761', 196, plates=0, streaks=.06)
    plate[(x % 32 < 2) | (y % 32 < 2)] *= .38
    plate[(x % 32 == 2) | (y % 32 == 2)] += .19
    plate[:, 0:9] = rgb('eae9dc')
    plate[:, 10:18] = rgb('f96426')
    plate[:, 123:] = rgb('858b99')
    solar = t.tile('cells', plate)
    cell = t.texture('solar', plate[::2, ::2])
    spar = s.tex(2)
    for sec in s.r.span(1.21, 2.98):
        for i in (0, 1):
            if not sec.marks[i]:
                sec.tiles[i] = solar
        sec.light *= 1.28
    for i, at in enumerate(s.row(1.28, 2.91, 5200)):
        line = s.r.line_at(s.r.s(at))
        azimuth = np.degrees(np.arctan2(-line.out[2], line.out[0]))
        for side in (-1, 1):
            base = line.at(side, 1850, -810)
            bearing = t.model('bearing%d' % len(t.models))
            strut(bearing, line.at(side, -190, -850), base, 710, spar)
            panel = t.model('wing%d' % len(t.models), pivot=base).move(base)
            # Tangents converge on the inside of the bend. Use a shallower
            # fan and narrower hinges so even the extended tips clear.
            heading = 29 - 4*i if side < 0 else azimuth
            span = 1440 if side < 0 else 1960
            panel.tube([(0,0,-span), (0,0,span)], 385, 6, spar, ends=True)
            length = 8800 if i % 3 else 6500
            for z in (140-span, span-140):
                strut(panel, (0,0,z), (side*length,0,z), 164, spar)
            edge = span-180
            for j in range(4):
                a = side*(420+j*(length-420)/4)
                b = a + side*((length-420)/4-95)
                panel.face([(a,0,-edge), (b,0,-edge), (b,0,edge), (a,0,edge)],
                           cell, lit=False, both=True, colour=(1.4,1.56,1.85))
            # Stagger the drive motors. Horizontal is full extension.
            keys = [(0, 71), (80, 71), (166, 6), (340, 6), (427, 71), (512, 71)]
            t.motion.keys(panel, [(frame, base, (heading, 0, -side*angle)) for frame, angle in keys],
                          phase=162-i*13)


def catch_tower(s):
    """The fork's decks double as the two rails of the catch carriage."""
    t = s.t
    foil, black, steel = [s.tex(i) for i in range(3)]
    yellow = rgb('ffb425')
    # The change of levels happens on either side of the stage. Centre
    # the mast on the actual rail pair, independent of section rounding.
    split = s.r.lanes[-1]
    lane = split['sections']
    centre = (lane[0].centre + lane[-1].centre)/2
    centre[2] = s.r.point(s.r.s(13))[2]
    centre[1] = 8000
    for side in (-1, 1):
        t.light.lamp(centre+V(7150, 6100, side*1310), (1.48, 1.69, 2.32), 12500)
        t.light.lamp(centre+V(-5800, -1800, side*5720), (1.65, .61, .19), 9060)
    # The propellant tanks are ring-welded stainless, with a dark engine
    # skirt, external feed lines and four open grid fins at the top.
    m = t.model('booster').move(centre)
    m.lathe([(0,-21200), (3170,-21200), (3170,-18600), (2860,-17100),
             (2860,14500), (3020,14600), (3020,16400), (2670,16600), (0,16600)],
            16, [black, black, steel, foil, steel, black, black, steel], around=8, both=True)
    for y in range(-15400, 14300, 3170):
        m.lathe([(2880,y), (2880,y+128)], 16, steel, around=8, both=True)
    # The high-contrast band crosses the pilot's sight line in the dive.
    m.lathe([(2900,-1850), (2900,-1230)], 16, colour=(.86,.88,.93), lit=False, both=True)
    for i in range(4):
        m = t.model('fin%d' % i).move(centre, i*90+45)
        m.box(-245, 245, -18000, 13900, 2700, 3090, steel, tile=(800, 5600))
        m.box(-2010, 2010, 13940, 14460, 2450, 6980, black, sides='lrfb')
        for x in range(-1800, 1801, 600):
            m.box(x-52, x+52, 13990, 14400, 2800, 6970, steel)
            m.box(-1980, 1980, 14030, 14360, x+4920, x+5010, steel)
    # Heavy legs, an open lift shaft and diagonal ties, seen through the
    # gap between decks. Keep the carriage guide rails on the near side.
    mast = centre+V(0, 0, 18500)
    for level in (-24000, 0):
        m = t.model('mast%d' % level).move(mast+V(0, level, 0))
        for sign in (-1, 1):
            for z in (-3240, 3240):
                x = sign*3240
                m.box(x-510, x+510, 140, 23900, z-510, z+510, steel, tile=4500)
            for j in range(4):
                y = j*6000
                z = 3240*sign
                strut(m, (-3240, y, z), (3240, y+6000, z), 440, foil)
                strut(m, (z, y, 3240), (z, y+6000, -3240), 440, foil)
            x = sign*2700
            m.box(x-210, x+210, 200, 23950, -4170, -3550, colour=yellow, lit=False)
        for y in range(0, 24000, 6000):
            m.box(-3890, 3890, y, y+640, -3890, 3890, black)
    # The locking jaws slide along the overhead beams. Both stop
    # clear of the pilot on the upper arm.
    for sign in (-1, 1):
        m = t.model('arm%d' % sign).move(centre)
        x = sign*3770
        for y in (7190, 10300):
            m.box(x-790, x+790, y, y+680, -10400, 17200, steel, tile=4100)
        for j in range(8):
            z = -10400+j*3450
            strut(m, (x, 7500, z), (x, 10300, z+3450), 520, foil)
            m.box(x-365, x+365, 7500, 10300, z-250, z+250, black)
        m.box(x-850, x+850, 7150, 7650, -10450, 15200, colour=yellow, lit=False)
        p = centre+V(x, 9000, 0)
        jaw = t.model('jaw%d' % sign, pivot=p).move(p)
        jaw.box(-880, 880, -1450, 1500, -3640, 3640, black)
        for z in (-2530, 0, 2530):
            jaw.box(-935, 935, -1410, 1420, z-430, z+430, colour=yellow, lit=False)
        out = p+V(0, 0, 7300)
        t.motion.keys(jaw, [(0, out), (90, out), (170, p), (390, p), (485, out), (550, out)])
    # Lay two contrasting tracks of paint. Carry the same colours down
    # the sill below each deck, readable as the roads go over one another.
    y, x = np.mgrid[:128, :128]
    base = roads.surface('363d48', 712, plates=2, seams=.35)
    start = s.r.index(split['start'])
    merge = s.r.index(split['end'])
    # Keep paint off the diagonally mapped faces where the two lanes
    # meet. End each stripe in a point before the shared graphite apron.
    apron = t.tile('joint', roads.surface('414956', 99, plates=0, streaks=.08, seams=0))
    for arm, ink, path in [('A', 'ffab24', list(s.r.span(split['start'], split['end']))),
                           ('B', '50e8f5', lane)]:
        stripe = (x < 19) | ((x < 39) & ((y+2*x) % 64 < 28))
        floor = mix(base, ink, roads.worn(stripe, 13))
        floor[:, 113:118] = rgb('ebe8dc')
        tile = t.tile('arm'+arm, floor)
        fade = (x < 19*y/128) | ((x >= 113) & (x < 118) & (y > 60))
        end = t.tile('tip'+arm, mix(base, floor, fade))
        for sec in s.r.sections[start-8:start]:
            sec.tiles[1 if arm == 'A' else 0] = tile
        for i, sec in enumerate(path):
            for h in (0, 1):
                if not sec.marks[h]:
                    sec.tiles[h] = end if i == len(path)-2 else tile
            if i % 6 == 0:
                m = t.model('rail%s%d' % (arm,i))
            a, b = sec.back, sec.front
            for side in (-1, 1):
                if side < 0 and sec.left_open:
                    continue
                def edge(line, h):
                    return line.at(side, 0, h)
                m.face([edge(a,-740), edge(b,-740), edge(b,-1630), edge(a,-1630)],
                       black, both=True)
                strut(m, edge(a,-1480), edge(b,-1480), 265, colour=rgb(ink), lit=False)
                top, bottom = (a, b) if i % 2 else (b, a)
                strut(m, edge(top,-230), edge(bottom,-1470), 245 if i%2 else 205, steel)
            sec.light *= 1.18
    for sec in [*s.r.sections[merge:merge+2], lane[-1]]:
        sec.tiles = [apron, apron]
    # A strip of lights set above the two actual mouths of the junction.
    m = s.model(split['start']+.14)
    m.box(-3860, 3860, 3660, 4740, -470, 470, black, sides='lrftu')
    for x, ink, text in [(-1930, '50e8f5', 'B  LOW'), (1930, 'ffab24', 'A  HIGH')]:
        sign = s.sign(text, '121724', ink)
        m.face([(x-1930,4740,-470), (x+1930,4740,-470), (x+1930,3660,-470),
                (x-1930,3660,-470)], sign, lit=False)
    for x in (-4100, 4100):
        m.box(x-270, x+270, -2200, 4480, -410, 410, steel)


def recovery(s):
    """The drone deck begins exactly at the first drivable edge after
    the gap. Draw the aiming rings on the two road faces themselves."""
    t = s.t
    steel, vents, foil = s.tex(2), s.tex(1), s.tex(0)
    yellow, white = rgb('ffbc2e'), rgb('e9f0ec')
    road = s.r.sections
    first = next(i+1 for i, sec in enumerate(road) if sec.flags & JUMP)
    y, x = np.mgrid[:128, :128]
    for j in range(4):
        sec = road[first+j]
        radius = np.hypot((127.5-x)*2, (j-1)*128-y-.5)
        tar = roads.surface('292d37', 433+j, plates=2, streaks=.23)
        marks = (abs(radius-209) < 10) | ((x > 122) & (radius > 105)) | (abs(radius-58) < 7)
        tar = mix(tar, white, roads.worn(marks, 740+j))
        band = (abs(radius-141) < 17) | ((x < 16) & ((x+y) % 48 < 26))
        tar = mix(tar, yellow, roads.worn(band, 340+j))
        sec.tiles = [t.tile('land%d' % j, tar)]*2
        sec.light = 1.42
    # The hull extends outboard of the collision rails, with two
    # thrusters tucked under each pontoon.
    m = t.model('recovery').move(road[first].back.mid, 180)
    inner = 6600
    m.box(-inner, inner, -2940, -1220, 0, 11200, vents, tile=3450)
    for sign in (-1, 1):
        # Give each apron panel and its pontoon the very same edge.
        # Even a shallow overlap breaks up at distant camera depths.
        x = sign*(inner+1620)
        stations = [0, 1780, 3560, 5340, 7120, 9310, 11500]
        for i, (z0, z1) in enumerate(zip(stations, stations[1:])):
            caps = 'b' if z0 == 0 else 'f' if z1 == stations[-1] else ''
            m.box(x-1620, x+1620, -1650, -490, z0, z1, steel, sides='lrtu'+caps)
            if i < 4:
                sec = road[first+i]
                edge = [m.matrix.T @ (line.at(sign, 0, -20) - m.place)
                        for line in (sec.back, sec.front)]
                m.face([*edge, (sign*inner,-490,z1), (sign*inner,-490,z0)],
                       steel, both=True, lit=False)
        m.box(x-1020, x+1020, -490, 1140, 4250, 7820, vents, top=foil)
        for z in (1240, 9600):
            m.tube([(x,-3890,z), (x,-1810,z), (x,-1290,z)], [1480,970,1560], 10, steel, ends=True)
            m.box(x-620, x+620, -490, 80, z-620, z+620, colour=yellow, lit=False)
            strut(m, (x,0,z), (x,2160,z), 215, foil)
            strut(m, (x,1930,z), (x,2610,z), 350, colour=white, lit=False)
        m.box(x-1590, x+1590, -1430, -640, -170, 0, colour=yellow, lit=False)
    # The high return span passes over the ship twice. Frame those
    # underpasses with the load-bearing triangles of the deck.
    for start, end in [(22.46, 22.83), (23.31, 23.66)]:
        m = t.model('spar%d' % len(t.models))
        for j, sec in enumerate(s.r.span(start, end)):
            a, b = sec.back, sec.front
            for side in (-1, 1):
                sill = [line.at(side, 0, -2470) for line in (a,b)]
                top = [line.at(side, 0, -640) for line in (a,b)]
                m.face([top[0], top[1], sill[1], sill[0]], vents, both=True)
                strut(m, top[j%2], sill[1-j%2], 340, foil)
                strut(m, *sill, 330, colour=yellow, lit=False)
            m.face([a.at(-1,0,-2470), a.at(1,0,-2470), b.at(1,0,-2470),
                    b.at(-1,0,-2470)], vents, both=True)
    s.shade(18.82, .59, 2)
    s.shade(19.55, .59, 2)


def boostback(s):
    """The riding surface wraps up onto the concave face of a grid fin.
    The cell webs follow the outer edge as the bank builds, then fall away."""
    t = s.t
    frame, skin = s.tex(2), s.tex(1)
    y, x = np.mgrid[:128, :128]
    black = roads.surface('343544', 611, plates=0, streaks=.16)
    # A heat-shield mosaic in two staggered rows of hexagons.
    def hexagon(u, v):
        dx, dy = abs(u % 32-16), abs(v % 64-32)
        return np.maximum(dx, .5*dx+.75*dy)
    seam = np.minimum(hexagon(x, y), hexagon(x+16, y+32))
    black[seam > 15] *= .48
    black[:, 0:8] = rgb('e9dfbf')
    black[(x < 39) & (x >= 12) & ((y+x) % 64 < 34)] = rgb('ff5919')
    tile = t.tile('thermal', black)
    curve = list(s.r.span(20.54, 22.66))
    for j, sec in enumerate(curve):
        for side in range(2):
            if not sec.marks[side]:
                sec.tiles[side] = tile
        if j % 4 == 0:
            m = t.model('gridfin%d' % j)
        a, b = sec.back, sec.front
        # Left is outside on the climbing right-hander. Webs are
        # perpendicular to the bank, giving glimpses of Earth through it.
        def rib(line, level):
            return line.at(-1, 270+level*640, -790+level*1540)
        height = min(5, 1+j//2, 1+(len(curve)-j)//2)
        for k in range(height):
            strut(m, rib(a,k), rib(a,k+1), (280, 860), frame, colour=1.7)
            strut(m, rib(a,k), rib(b,k), (800, 250), skin)
        strut(m, rib(a,height), rib(b,height), 360, colour=(1,.45,.09), lit=False)
        if j % 4 == 0:
            t.light.lamp(rib(a,1), (1.35,.47,.23), 6190)
    # A hollow pivot at the centre of the sweep.
    m = t.model('finhinge').move(V(101220, 0, 22680))
    m.lathe([(0,-9400), (3240,-9400), (3840,-4380), (2840,-3620), (2840,9640),
             (3580,10200), (3580,13600), (0,13600)], 12,
            [skin, frame, skin, frame, skin, frame, skin], around=6)
    for h in (-3910, 9600, 12800):
        m.lathe([(3660,h), (3660,h+510)], 12, colour=(1,.5,.12), lit=False, both=True)


def sponsors(s):
    """Trackside screens. Bold silhouettes survive the 16-colour palette
    and the brief view across the outside of a bend."""
    steel, black = s.tex(2), s.tex(1)

    def screen(name, paper, layers):
        p = canvas(128, 40, paper)
        for ink, draw in layers:
            p = mix(p, ink, mask(128, 40, draw))
        p[1::2] *= .90
        return s.t.texture(name, p)

    space = screen('launch', '112645', [
        ('ffffff', lambda p: letters(p, 'SPACE', 5, 15, 14, 1.24, .74, .30, .15)),
        ('ffffff', lambda p: p.poly([(85,14),(92,14),(94,24),(101,14),(106,14),(108,24),
                                     (116,14),(123,14),(110,30),(103,30),(101,22),(95,30),(88,30)])),
        ('69dffa', lambda p: p.poly([(80,11),(99,7),(127,4),(111,4),(93,6)]))])
    flux = screen('flux', 'ffcb0d', [
        ('161422', lambda p: letters(p, 'FLUX', 43, 9, 22, 1.65, .60, .30, .23)),
        ('161422', lambda p: p.poly([(0,0), (42,0), (27,40), (0,40)])),
        ('ffcb0d', lambda p: p.poly([(21,4), (34,4), (22,16), (31,16), (6,37),
                                     (15,23), (6,23)]))])
    soda = screen('ion', 'ef1737', [
        ('ffb115', lambda p: p.disc(21,20,17)),
        ('ffffee', lambda p: p.ring(21,20,17,3)),
        ('ef1737', lambda p: p.poly([(3,25),(14,16),(26,17),(39,10),(39,17),(26,24),(14,23),(4,30)])),
        ('ffffee', lambda p: letters(p, 'ION', 40, 9, 21, 1.49, .54, .32, .20)),
        ('ffffee', lambda p: letters(p, 'POP', 100, 11, 9, 1.28, .59, .26, .19)),
        ('ffdd65', lambda p: p.poly([(98,25),(126,25),(124,30),(96,30)]))])
    link = screen('link', '091626', [
        ('096cd9', lambda p: p.poly([(0,40),(0,32),(55,18),(128,4),(128,8),(61,25)])),
        ('32e5fc', lambda p: p.poly([(1,30),(5,19),(1,12),(10,12),(17,2),(20,12),(30,13),
                                     (24,20),(25,32),(15,27),(5,35)])),
        ('071936', lambda p: p.disc(11,17,2)),
        ('071936', lambda p: p.line([(16,18),(19,16),(22,18)], 1.8)),
        ('071936', lambda p: p.line([(10,21),(14,24),(19,21)], 1.6)),
        ('ffffff', lambda p: letters(p, 'STARWINK', 31, 13, 14, 1.1, .56, .29, .14))])

    def board(at, distance, height, ad, angle, width=7800):
        m = s.model(at, distance, height)
        # Angle the screens into the approach. Brace the foot back
        # against the deck and leave the checkpoint's sight line open.
        a = np.radians(angle)
        x, y, z = m.matrix.T
        m.frame(m.place, x*np.cos(a)-z*np.sin(a), y, z*np.cos(a)+x*np.sin(a))
        w, h = width/2, width*5/32
        m.box(-w,w,-h,h,-100,300,black, sides='lrftu')
        m.face([(-w,h,-100),(w,h,-100),(w,-h,-100),(-w,-h,-100)], ad, lit=False, split=2600)
        for side in (-1, 1):
            u = side*(w+70)
            m.box(u-80,u+80,-h-120,h+120,-160,10,steel)
            strut(m, (side*w*.62,-h,110), (side*140,-height-400,110), 300, steel)
        edge = m.matrix.T @ (s.r.point(s.r.s(at), np.sign(distance)*1600, -460)-m.place)
        strut(m, (0,-height-400,110), edge, 460, black)

    for side in (-1, 1):
        board(0, side*6330, 2310, space, side*15, 7560)
    # Follow the red shoulder to the pit gantry. Set it back from the
    # junction so the game's direction arrow can pass in front first.
    entry, merge = s.r.pits
    lane = s.r.lanes[0]['sections']
    y, x = np.mgrid[:128, :128]
    lead = roads.surface('414956', 99, plates=2, seams=.28)
    lead[:, :14] = rgb('e31836')
    lead[(x > 17) & (x < 29) & ((y+x*2) % 64 < 36)] = rgb('fff4e0')
    paint = s.t.tile('service', lead)
    for sec in s.r.sections[entry-6:entry]:
        sec.tiles[0] = paint
    # Keep the stretched junction faces clear of directional arrows.
    for sec in (lane[0], lane[-1]):
        sec.tiles = ['joint', 'joint']
    for i in (entry, entry+1, merge, merge+1):
        s.r.sections[i].tiles[0] = 'joint'
    pit = screen('service', 'cc1033', [
        ('ffffff', lambda p: (p.rect(7,16,35,24), p.rect(17,6,25,34))),
        ('ffffff', lambda p: letters(p, 'PIT', 44, 8, 24, 1.45, .69, .32, .09))])
    m = s.t.model('pitgate').move(lane[2].back.at(-1, 450, 0), 90)
    m.box(-180,920,-740,-230,-300,300,black)
    # The display is the front of the enclosure. Neither the mounting
    # post nor a second dark face extends behind the lettering.
    m.box(-180,180,-230,2680,-230,230,steel,sides='lrfb')
    m.box(-260,3420,2680,3910,-250,260,black, sides='lrftu')
    m.face([(-260,3910,-250),(3420,3910,-250),(3420,2680,-250),(-260,2680,-250)],
           pit, lit=False)
    for at, distance, height, ad, angle in [
            (3.84, -6010, 2220, flux, -29), (5.74, 5810, 2440, soda, 40),
            (8.61, -5400, 3310, link, -56), (10.08, 6230, 3530, flux, 27),
            (15.26, 6960, 3630, soda, 32), (19.86, -5820, 2290, link, -33),
            (21.68, -6710, 3210, flux, -25), (24.14, 6220, 3270, space, 35),
            (26.09, -6110, 3520, soda, -40), (27.08, -5760, 2050, link, -39)]:
        board(at, distance, height, ad, angle)


def welder(s):
    """A yellow maintenance pod perched over the starboard sill.
    The welding tip reaches inwards, flush with the last panel seam."""
    t = s.t
    steel, black = s.tex(2), s.tex(1)
    yellow, white = rgb('ffb614'), rgb('e2efff')
    joint = s.r.sections[s.r.index(4.62)].back
    p = joint.right+V(0, 1360, -1160)
    m = t.model('rivet', pivot=p).move(p, 90)
    m.box(-675,675,-395,420,-490,575,black, taper=.82)
    m.box(-725,725,165,545,-525,510,colour=yellow,lit=False,taper=.79)
    m.box(-510,510,-455,-295,-495,485,steel)
    # One blue glass eye under a protective brow, flanked by two jets.
    m.tube([(0,-50,-490),(0,-50,-645)], 272, 8, steel)
    m.tube([(0,-50,-650),(0,-50,-695)], 194, 8, colour=rgb('3bf6ff'), ends=True, lit=False)
    for hand in (-1, 1):
        x = hand*875
        m.box(x-188,x+188,-250,252,-320,300,colour=yellow,lit=False)
        m.tube([(x,-405,0),(x,-249,0)], [196,136], 6, steel, ends=True)
        m.box(x-116,x+116,-54,32,-350,-315,colour=white,lit=False)
    strut(m, (280,420,30), (420,958,30), 62, steel)
    m.box(345,495,875,1025,-45,105,colour=rgb('ff3320'),lit=False)
    tip = (-1230,-1334,0)
    strut(m, (-325,-335,0), (-1070,-610,0), 196, colour=yellow, lit=False)
    strut(m, (-1070,-610,0), tip, 130, steel)
    m.tube([(-1070,-610,-122),(-1070,-610,122)], 180, 8, black, ends=True)
    # Lift before crossing the track. Even a boosted approach should
    # see daylight under the tool as the ship goes by.
    t.motion.keys(m, [(0,p), (5,p+V(0,1180,0)), (12,p+V(800,3950,1610),(0,0,-21)),
                      (24,p+V(5150,6660,8650),(32,0,-34)), (55,p+V(16000,16100,33500))],
                  lap=2, wait=True, radius=11200)
    # A pulsing arc and short, broken streaks, all additive like XL's exhaust.
    spark = t.model('arc', pivot=p).move(p, 90)
    flare = t.texture('spark', halo(32, '38bbff', 1.8, .24), kind='glow', own=True)
    t.motion.flash(flare, 1, '11-10-1110', dark=.3)
    x, y, z = tip
    spark.face([(x-880,y+880,z-72),(x+880,y+880,z-72),(x+880,y-880,z-72),
                (x-880,y-880,z-72)], flare, glow=True, both=True, lit=False)
    rng = np.random.default_rng(901)
    for j in range(15):
        end = np.array(tip)+V(rng.uniform(-1550,600),rng.uniform(270,1450),rng.uniform(-560,0))
        d = end-tip
        base = end-d*rng.uniform(.25,.73)
        w = unit(V(-d[1],d[0],0))*49
        spark.face([base+w,base-w,end-w,end+w], flare, glow=True, both=True, lit=False,
                   colour=(1.9,1.6,.35) if j%2 else 1.8)
    t.motion.keys(spark, [(0,p),(1,p,None,False)], lap=2, wait=True, radius=11200)


def ignition(s, ship):
    """The tanker waits beside the transfer until its departure slot."""
    p = ship.place
    axis = ship.matrix[:,1]
    flight = [(frame,p+axis*d) for frame,d in [(0,0),(7,0),(19,1430),(34,9850),
                                                (52,34300),(77,96300),(107,204000)]]
    s.t.motion.keys(ship, flight, lap=3, wait=True, earlier=True, radius=47900)
    exhaust = s.t.model('burn', pivot=p).frame(p, *ship.matrix.T)
    y, x = np.mgrid[:64,:32]
    u, v = abs(x-15.5)/16, y/63
    plume = np.clip(1-u/(1.01-.84*v),0,1)**1.4*(1-v)**.65
    colour = mix(rgb('fff4bd'), '257cff', np.minimum(1, u+v*2))
    fire = s.t.texture('jet', colour*plume[...,None]*1.8, kind='glow', own=True)
    s.t.motion.flash(fire, 2, '11-1-11', dark=.65)
    for k in range(6):
        a = k*np.pi/3
        r = 1030 if k%2 else 544
        nozzle = V(r*np.cos(a),-9750,r*np.sin(a))
        for w in (V(825,0,0), V(0,0,825)):
            tail = nozzle-V(0,10900 if k%2 else 7600,0)
            exhaust.face([nozzle-w,nozzle+w,tail+w*2,tail-w*2], fire, glow=True, lit=False, both=True)
    s.t.motion.keys(exhaust, flight, lap=3, radius=47900)


def freight(s):
    """An orbital gantry crane with a detached, banked road cassette."""
    t = s.t
    black, metal = s.tex(1), s.tex(2)
    enamel = rgb('ff9e12')
    p = s.r.point(s.r.s(25.72), -12500, 7500)
    m = t.model('haulage', pivot=p).move(p)
    # Short chord of track across the frame. Expose the tops of the
    # road tiles, the cut ends, and the load-bearing zigzag below.
    floor = roads.surface('596479', 271, plates=3)
    floor[:13] = rgb('faf6c5')
    floor[14:24] = rgb('d63b18')
    surface = t.texture('cargo', floor[::2,::2])
    pad = t.texture('freightpad', roads.speed_pad(2)[::2,::2]*[.17,.55,1.8])
    def corner(i, edge, h=0):
        angle = (i-4)*.114
        radius = 15900+edge*1880
        return V(radius*np.sin(angle),edge*1160+h,radius*np.cos(angle)-15900)
    for i in range(8):
        for hand in (-1,1):
            a,b = corner(i,hand),corner(i+1,hand)
            m.face([a,b,corner(i+1,0),corner(i,0)], pad if i==3 else surface,
                   uv=[(0,1),(0,0),(1,0),(1,1)], both=True, lit=False)
            m.face([a,b,b-V(0,850,0),a-V(0,850,0)], black, both=True)
            # Each rail follows a concentric arc. Neighbouring spans use
            # the same four corner points, including on the banking.
            for h,w,depth in [(235,120,235),(-1450,117,117)]:
                def section(j):
                    angle = (j-4)*.114
                    out = V(np.sin(angle),0,np.cos(angle))
                    centre = corner(j,hand,h) + out*hand*w
                    return [centre+out*x+V(0,y,0) for x,y in [(-w,depth),(w,depth),(w,-depth),(-w,-depth)]]
                left,right = section(i),section(i+1)
                for j in range(4):
                    m.face([left[j-1],left[j],right[j],right[j-1]],metal,both=True)
                if i == 0:
                    m.face(left,metal,both=True)
                if i == 7:
                    m.face(right,metal,both=True)
            strut(m, a-V(0,730,0), b-V(0,1450,0), 170, metal)
    for i in (0,8):
        a,b = corner(i,-1),corner(i,1)
        m.face([a,b,b-V(0,850,0),a-V(0,850,0)],metal,both=True)
    m.box(-4220,4220,2760,3580,-540,540,colour=enamel,lit=False)
    m.box(-1420,1420,3260,4790,-1040,1040,metal,taper=.68)
    m.box(-990,990,3560,4280,-1100,1100,black)
    m.box(-695,695,3660,4150,-1130,-1100,colour=rgb('70deff'),lit=False)
    for i, hand in [(2,-1),(6,1)]:
        x = hand*3700
        for side in (-1,1):
            grip = corner(i,side)
            elbow = V(x,3150,side*2760)
            strut(m, (x,3150,0), elbow, 510, metal)
            strut(m, elbow, grip, 355, colour=enamel, lit=False)
            m.box(x-1090,x+1090,2630,4150,side*1970-590,side*1970+590,black)
            m.box(x-780,x+780,3040,3640,side*1970-634,side*1970+634,colour=enamel,lit=False)
            m.box(x-1160,x-1080,3040,3720,side*1970-440,side*1970+440,
                  colour=rgb('58f4ff'),lit=False)
            m.tube([(x-1100,3360,side*1970),(x-2110,3360,side*1970)], [266,25], 6,
                   colour=rgb('67dfff'),lit=False)
    t.motion.keys(m, [(0,p,(172,17,4)),(425,p+V(-7400,3100,0),(198,15,-7)),
                      (850,p+V(1930,1500,-6930),(183,18,2)),(1275,p+V(9800,-1050,-2300),(157,22,9)),
                      (1700,p,(172,17,4))])


def rim(model, radius, width, materials, *, colour=1, mount=None, lamps=False):
    """A square-section rim in the XY plane. The adjacent panels share
    the same four vertices at each mitre, even after integer packing."""
    count = len(materials)
    half = width / 2
    bevel = np.pi / count
    radial = half / np.cos(bevel)
    sections = []
    for j in range(count):
        angle = 2*np.pi*j/count
        out = V(np.cos(angle), np.sin(angle), 0)
        tangent = V(-out[1], out[0], 0)
        # Clip the four mounting corners flat. The support and the lamp
        # grow out of those faces instead of passing through the skin.
        socket = mount is not None and j % 4 == 0
        for offset in ((-350, 350) if socket else (0,)):
            centre = out * (radius - abs(offset)*np.tan(bevel)) + tangent*offset
            corners = [centre + out*r + V(0, 0, z) for r, z in
                       ((-radial, -half), (radial, -half), (radial, half), (-radial, half))]
            sections.append((corners, j, out if offset < 0 else None))

    for i, (a, j, socket) in enumerate(sections):
        b = sections[(i+1) % len(sections)][0]
        for k in range(4):
            face = [a[k], a[k-1], b[k-1], b[k]]
            if socket is None or k in (1, 3) or (k == 0 and not lamps):
                model.face(face, materials[j] if socket is None else mount, colour=colour)
                continue
            lamp = k == 0
            centre = np.mean(face, axis=0)
            tip = socket * (4460 if lamp else radius*1.45)
            size = 245 if lamp else 350
            end = [tip + (p-centre)*V(size/350, size/350, size/half) for p in face]
            ink = dict(colour=(1,.45,.14), lit=False) if lamp else dict(texture=mount)
            for n in range(4):
                model.face([face[n-1], face[n], end[n], end[n-1]], **ink)
            model.face(end, **ink)


def make():
    s = Stage(0)
    t = s.t
    orbit(t)
    foil, hatch, steel, copper = [s.tex(i) for i in range(4)]
    s.deck(hatch, 740)
    solar_wing(s)
    catch_tower(s)
    recovery(s)
    boostback(s)
    sponsors(s)
    # Pressurised pit modules share a docking collar with each tanker.
    for a, b, side in [(.64, 1.3, -1), (4, 5.13, 1), (25.62, 26.53, 1)]:
        for j, at in enumerate(s.row(a, b, 9300)):
            m = s.model(at, 6150*side, 700, 2010)
            if m:
                # Join the docking collar to the hull on a shared ring.
                # The hatch has a flat, sealed end and a bevel at its lip.
                m.tube([(0, 0, -4700), (0, 0, -4560), (0, 0, -4220), (0, 0, -3600),
                        (0, 0, 3600), (0, 0, 4700)],
                       [970, 1190, 1190, 2020, 2020, 970], 10, foil if j % 3 else steel, around=5, ends=True)
                m.box(-610, 610, 1810, 2440, -1180, 1180, hatch)
                m.box(-4350, 4350, -2040, -1290, -490, 490, steel)
    # The two materials meet on shared meridians. Continue the skirt
    # across the engine bay to a solid thrust plate behind the nozzles.
    for j, (at, x, h, angle) in enumerate([(.42, 11200, 3800, 63), (5.42, -11900, 3950, -48),
                                           (15.5, 12400, 3900, 18), (4.74, 0, 5790, -84)]):
        m = s.model(at, x, h, moving=True)
        m.name = ['FuelTender','OrbitalLaunch','DockedTanker','Flyover'][j]
        p = m.place
        m.move(p, 0 if j == 3 else 20+j*45, pitch=angle)
        profile = [(1630, -9300), (1630, -7400), (1630, -7170), (1630, -4300), (1630, 0), (1630, 3100), (1580, 5400),
                   (1230, 7350), (690, 8840), (0, 9700)]
        m.lathe(profile, 10, [foil, steel] + [foil]*(len(profile)-3), around=5, sweep=225, start=-112.5, both=True, colour=1.35)
        m.lathe(profile, 6, [hatch, steel] + [hatch]*(len(profile)-3), around=3, sweep=135, start=112.5, both=True, colour=.59)
        m.lathe([(0, -9070), (1470, -9070), (1490, -9300), (1630, -9300)], 16,
                [steel, hatch, foil], around=8, both=True)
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
                          trigger=3.79, lap=1)
        if j == 1:
            ignition(s, m)
    welder(s)
    freight(s)
    # Look through the missing wall of the dock into the payload bay.
    for at, hand in [(7.21, -1), (7.67, 1)]:
        m = s.model(at, 9290, 1150)
        m.tube([(0,-5750,0), (0,4490,0)], 2490, 12, foil, around=6, ends=True)
        for y in (-2180, 1270, 3660):
            m.tube([(0,y,0), (0,y+490,0)], 2610, 12, hatch, around=6)
        for z in (-1620, 1620):
            strut(m, (-4940, -3280, z), (-4600, 2230, z), 680, steel)
            strut(m, (-4600, 2230, z), (-1430, 3580, z*hand), 590, foil)
    # An entire wheel rises above the far lobe, viewed edge-on heading
    # west, then face-on through the switchback. Its axis is world Z.
    pivot = V(149000, 19400, 175000)
    m = t.model('habitat', pivot=pivot).move(pivot)
    m.tube([(0, 0, -7020), (0, 0, 6200)], 3280, 12, steel, around=6, ends=True)
    rim(m, 16900, 2900, [hatch if i % 8 == 0 else foil for i in range(32)], colour=1.65)
    rim(m, 14600, 1560, [steel]*32)
    for i in range(0, 32, 4):
        a = V(np.cos(i*np.pi/16), np.sin(i*np.pi/16), 0)
        for sign in (-1, 1):
            strut(m, a*2500+V(0,0,sign*5400), a*16800, 950 if sign == 1 else 860, foil)
        strut(m, a*14500, a*19600, 2100, hatch)
        strut(m, a*19500, a*20400, 890, colour=(1,.44,.16), lit=False)
    t.motion.spin(m, 'z', 2180)
    # Deep-space dishes on the dark outbound leg. The feed horns and
    # three legs cast a silhouette against each broad aluminium bowl.
    # Keep the return dish outside the SpaceW board's silhouette from both rails.
    for at, side, scale in [(10.41, 17000, .87), (24.02, 19000, .84)]:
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
    for a, b, side in [(3.08, 4, -1), (8.45, 10, 1), (25.1, 26.7, 1)]:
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
    for a, b, side in [(8.63, 9.87, -1), (14.91, 15.98, 1), (24.66, 25.34, -1)]:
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
    for n, at in enumerate([6.55, 17.28, 17.45, 17.62]):
        m = s.model(at, 0, 1620, moving=True)
        m.name = 'DockRing%d' % n
        radius = 5940 if 1 <= n <= 3 else 5330
        rim(m, radius, 1290, [hatch, foil, foil, foil]*4, mount=steel, lamps=n != 0)
        if n:
            t.motion.spin(m, 'z', 505 if n == 2 else -655)
        s.shade(at)
    s.beacons(17, 18, 4800, 1320, -1, 'fff0bf')
    s.beacons(17, 18, 4800, 1320, 1, 'fff0bf')
    t.opening_view = (237, 162, 5900)
    return t
