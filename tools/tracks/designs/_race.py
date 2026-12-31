"""Racing line, graphics and light shared by the five courses."""
from pathlib import Path
import numpy as np
from PIL import Image

from kit import Profile, Track, Light, place, roads, sky
from kit.layout import SPEED_UP
from kit.paint import canvas, grain, mix, noise, on_wall, rgb, written
from . import _routes, _passages, _miniatures

ART = Path(__file__).resolve().parents[1] / 'art'
# Menu order also selects the corresponding road art and lighting.
COURSES = [
    ('KARMAN LINE', 'SPACEW  LOW EARTH ORBIT', 2, '666c7a', 'ff5826', 'e4e6dc'),
    ('THEED FALLS', 'NABOO  PALACE DISTRICT', 1, '807970', '1f534c', 'ffe7ae'),
    ('KOBE PIER 7', 'JAPAN  PORT ISLAND', 2, '737786', 'ffb420', 'e1e7dc'),
    ('HEKLA', 'ICELAND  STEAM FIELD', 2, '665e59', 'da3920', 'dedbc7'),
    ('TIBANNA', 'BESPIN  GAS MINE', 3, '8c7466', '782725', 'f3d4a1'),
]

# First section after an apex for the boost, outside lane before the next
# turn for the pickup. Two consecutive pads are a commitment to that line.
BOOSTS = [
    ('r1.35 l2.4 b4.43 l5.25 r6.33 l8.4 r9.39 r12.25 l14.12 r16.4 r17.28 b17.71 l19.46 r21.32 r22.32 l23.4 r24.5 l25.33 b26.54',
     [0.72, 3.45, 5.5, 7.49, 9.6, 11.6, 13.74, 15.34, 20.47, 22.52, 25.4, 26.69]),
    ('l1.45 r3.29 l4.37 r5.66 r6.45 l8.45 r10.3 l11.3 r13.54 l15.23 r16.38 r18.28 l20.4 r21.4',
     [.65, 2.7, 4.7, 7.6, 9.3, 12.5, 14.5, 15.8, 17.5, 19.5]),
    ('r1.4 l2.4 r4.28 l5.32 r7.38 l8.5 r9.42 l11.44 r13.32 l15.4 r16.19 l16.6 r17.35 r19.38 l20.45 r22.3',
     [.73, 3.45, 6.38, 9.57, 12.53, 15.38, 18.41]),
    ('l1.32 r2.4 l4.37 r6.31 l7.42 r9.4 l11.46 b13.05 l13.5 r14.42 l16.37 r17.34 r19.35 l20.32 r22.26 l24.4 r25.4 r26.42',
     [.5, 3.46, 5.43, 8.42, 10.37, 12.56, 15.5, 18.5, 21.4, 23.5, 25.78]),
    ('r.46 l2.36 r3.47 l5.42 l7.25 r9.45 r10.4 r12.4 l15.5 r17.4 l20.38 r21.5 l23.39 r24.45 l26.35 r28.4 r29.52 l31.42 r33.4 l34.55',
     [1.36, 4.35, 6.51, 8.45, 10.78, 14.38, 18.6, 22.34, 25.4, 27.4, 30.45, 32.43])
]

# Covered stretches, including open galleries. The remainder are open to the sky, including
# the two extra lanes. Shadow bands on the approaches announce the change.
COVERS = [[(6.65, 8.45)], [(7.12, 8.62), (12.45, 14.6)], [(6.42, 8.7), (19.92, 21.25)],
          [(4.47, 6.6), (20.45, 22.42)], [(3.45, 5.5), (23.5, 25.2)]]
LIGHTS = [
    ((-.77, .62, .4), (1.32, 1.23, 1.12), (.24, .32, .49), (.09, .12, .22)),
    ((.75, .76, -.4), (1.1, 1, .77), (.48, .56, .65), (.38, .31, .23)),
    ((-.55, .42, -.55), (.45, .51, .63), (.39, .48, .66), (.12, .13, .22)),
    ((.4, .55, .85), (.96, .8, .65), (.45, .47, .54), (.32, .21, .19)),
    ((-.68, .36, -.7), (1.5, 1.1, .65), (.61, .46, .47), (.46, .22, .18))
]


def material(i, size=64):
    with Image.open(ART / 'surfaces.png') as source:
        x, y = i % 4, i // 4
        w = source.width / 4
        return np.asarray(source.crop((x*w+3, y*w+3, (x+1)*w-3, (y+1)*w-3))
                          .resize((size, size), Image.Resampling.LANCZOS), float) / 255


def horizon(t):
    # Match each horizon to the eye height on its course. Blend the overlap
    # across north using corresponding edge pixels to close the cylinder.
    row = t.order-1
    with Image.open(ART / 'horizons.png') as source:
        strip = source.crop((0, row*256+3, 1536, (row+1)*256-4))
        img = np.asarray(strip.resize((1344, 192), Image.Resampling.LANCZOS), float) / 255
    img[:, :64] = mix(img[:, -64:], img[:, :64], np.linspace(0, 1, 64)[None, :, None])
    img = np.roll(img[:, :1280], [330, 114, -245, -600][row], axis=1)
    low, high = [(-24, 28), (-13, 38), (-17, 34), (-26, 28)][row]
    if row != 2:
        # Carry the clouds beyond the top of the source panorama, then
        # fade into the cap. Preserve the original horizon and scale.
        blend = np.linspace(0, 1, 64)[:,None,None]
        cap = np.mean(img[:8], axis=(0,1))
        upper = img[:64][::-1]*blend**2 + cap*(1-blend**2)
        img = np.concatenate([upper,img])
        slope = np.tan(np.radians(high))
        high = np.degrees(np.arctan(slope + (slope-np.tan(np.radians(low)))/3))
    if row == 2:
        # Keep the summit low in the frame. Continue the ash column up
        # into the cap, fading to a common colour before the last row.
        h, w = 128, img.shape[1]
        # Continue the turbulent edge into the wind. Sample an actual
        # band of the cloud, since stretching one scanline leaves streaks.
        up = np.linspace(1, 0, h)[:, None]
        dust = noise(w, h, 42, 19, 6, stretch=(1.6, .85))
        drift = noise(w, h, 29, 128, 5)
        x = np.arange(w) - up*(113 + 94*(drift-.5))
        y = np.minimum(up*130, 48)*(.27+.73*dust)
        cloud = img[np.rint(y).astype(int), np.rint(x).astype(int) % w]
        cloud *= (1+(dust-.5)*np.minimum(up*9, 1)*.78)[..., None]
        extension = mix(cloud, rgb('34333e'), up**1.2)
        img = np.concatenate([extension, img])
        low, high = -19, 45
    sky.panorama(t, lambda *args: img, low, high, columns=20, rows=len(img)//64)


def road_art(t):
    n = t.order
    base, ink, white = COURSES[n][3:]
    # Use the streaks as a guide for a line into each corner. Each venue has
    # its own edge signature and an unmarked variant for breathing room.
    y, x = np.mgrid[:128, :128]
    asphalt = roads.surface(base, 317+n, plates=[4, 0, 2, 0, 3][n], streaks=.31, clouds=.24, speck=.105)
    asphalt *= (.6 + .4*np.minimum(x/30, 1))[:, :, None]
    margin = [(x < 16) & (y > x*1.6) & (y < 96+x*1.6),
              (x < 22) & (abs(y-64) < 56-1.9*x),
              (x < 22) & ((y-x*1.6) % 64 < 40),
              (x < 32) & (y < 108-x*3),
              (x < 24) & (abs(y-64) > x*1.7)][n]
    marked = mix(asphalt, ink, roads.worn(margin, 8, .45)*.94)
    marked[:, 2:5] = rgb(white)*.83
    t.tile('road', marked)
    t.tile('clean', asphalt)
    t.tile('dash', mix(marked, white, roads.worn((x > 123) & (y < 81), 5)))
    t.tile('apex', mix(marked, white, roads.worn((x > 22) & (abs(y-101+.72*x) < 10), 14, .5)*.64))
    t.tile('grid', roads.grid(asphalt, white, ink, 3))
    t.tile('start', roads.start(white, '171518', 8))
    t.tile('speed', roads.speed_pad(2))
    t.tile('weapon', roads.weapon_pad(7))
    t.tile('pit', roads.pit(3))
    wall = material([1, 10, 10, 10, 14][n], 128)*[.8, 1, .74, .85, .59][n]
    wall[:12] = rgb(white)*.83
    wall[14:24] = rgb(ink)*.9
    wall[100:] *= .4
    t.tile('rail', on_wall(wall))
    chevron = ((x + abs(y-62)*.72) % 65 < 32) & (y > 9) & (y < 111)
    t.tile('guide', on_wall(mix(wall*.62, white, roads.worn(chevron, 11))))
    r = t.road
    barrier = [(0, 0), ([250, 110, 85, 360, 200][n], [520, 720, 590, 650, 500][n])]
    rail = Profile(barrier, ['rail'])
    for sec in r.sections:
        sec.profile = rail
    for i, sec in enumerate(r.sections[:r.main]):
        turn = np.cross(sec.heading, r.sections[sec.next].heading)[1]
        look = r.sections[(i+5) % r.main].heading
        coming = np.cross(sec.heading, look)[1]
        tile = 'apex' if abs(turn) > .14 and i % 3 == 0 else ['road', 'road', 'dash', 'road', 'clean', 'clean'][i % 6]
        sec.tiles = [tile]*2
        if abs(coming) > .49:
            sec.profile = Profile(barrier, ['guide' if coming > 0 else 'rail'],
                                  right=['guide' if coming < 0 else 'rail'])
    for a, b in COVERS[n]:
        for k, sec in enumerate(r.span(a, b)):
            sec.light = .75 if k % 4 == 0 else .42
            sec.tint = [(1, 1.3, 1.8), (.58, 1.25, 1.25), (1.8, 1, .48), (2, .68, .36), (1.8, .96, .53)][n]
    boosts, items = BOOSTS[n]
    for pad in boosts.split():
        r.speed(float(pad[1:]), pad[0])
    for i, at in enumerate(items):
        r.weapon(at, 'lr'[i % 2])
    for lane in r.lanes:
        if not lane['red']:
            path = lane['sections']
            # Reward clearing the pipe bend with an exit boost.
            pads = [path[5]] if n == 4 else path[5:-4:7]
            for sec in pads:
                sec.tiles[0] = 'speed'
                sec.marks[0] = SPEED_UP
            if n == 4:
                path[-3].tiles[1] = 'speed'
                path[-3].marks[1] = SPEED_UP
    if n in (1, 4):
        # Keep the kerb on the outside of the road. A stripe across
        # the shared diagonal looks like the end of the racing line.
        fork = r.lanes[0]
        joint = t.tile('joint', roads.surface(base, 317+n, streaks=.08, clouds=.19, speck=.105))
        # Mirrored arrowheads point into the two lanes before the nose.
        diverge = np.abs(y-38-np.abs(x-49)*.87)
        arrow = (x > 14) & (x < 111) & (diverge < 14)
        stripe = mix(marked, ink, roads.worn(arrow, 26))
        stripe = mix(stripe, white, roads.worn(arrow & (diverge < 6), 19))
        split = t.tile('split', stripe)
        entry = r.index(fork['start'])
        for sec in r.sections[entry-2:entry]:
            sec.tiles = [split, split]
        for at in (fork['start'], fork['end']):
            i = r.index(at)
            for sec in r.sections[i:i+2]:
                sec.tiles[0] = joint
        for sec in (fork['sections'][0], fork['sections'][-1]):
            sec.tiles = [joint, joint]
    if n == 4:
        r.repair_strip(.24, .75)
    r.grid()


def course(index):
    name, text, speed, base, accent, white = COURSES[index]
    plan = [_routes.karman, _routes.theed, _routes.kobe, _routes.hekla, _routes.bespin][index]
    t = Track(name, ['karman', 'theed', 'kobe', 'hekla', 'tibanna'][index], speed, index, plan(), Light(*LIGHTS[index]))
    t.text = text
    t.seconds = [(20, 21, 20), (22, 21, 21), (18, 18, 19), (18, 19, 18), (20, 20, 20)][index]
    t.menu_landmarks = getattr(_miniatures, t.model_name)
    t.menu_colours = (rgb(base), rgb(accent)*.75, rgb(white), (1, .92, .2))
    t.weather = int(index == 2)
    road_art(t)
    return t


class Stage:
    """Place models relative to the racing line. Keep buildings out of
    adjacent bends and both sides of the forks."""
    def __init__(self, index):
        self.t = course(index)
        self.r = self.t.road
        self.clear = place.Clear(self.r)
        self.rng = np.random.default_rng(index + 9700)
        self.textures = {}
        if index:
            horizon(self.t)
        self.start()
        _passages.build(self, COVERS[index])

    def tex(self, i):
        if i not in self.textures:
            self.textures[i] = self.t.texture('sheet%d' % i, material(i, 96 if i in (4, 8, 12, 13, 15) else 64))
        return self.textures[i]

    def model(self, at, side=0, up=0, radius=0, upright=True, moving=False):
        frame = place.frame(self.r, at, side, up, upright=upright)
        x, y, z = frame[0]
        if radius and self.clear.edge(x, z) < radius:
            return None
        return self.t.model('s%d' % len(self.t.models), pivot=frame[0] if moving else None).frame(*frame)

    def row(self, a, b, spacing):
        return [self.r.place(s) for s in place.steps(self.r, a, b, spacing)[:-1]]

    def shade(self, at, dim=.5, length=1):
        i = self.r.index(at)
        for j in range(length):
            self.r.sections[(i+j) % self.r.main].light *= dim

    def sign(self, label, paper, ink, slant=.18):
        p = mix(canvas(128, 32, paper), ink, written(128, 32, label, height=19, weight=1.14, slant=slant))
        return self.t.texture(label, grain(p, .06))

    def start(self):
        n = self.t.order
        _, _, _, _, ink, white = COURSES[n]
        if n < 2:
            # Custom start structures leave the centre to the checkpoint.
            # Karman uses outboard screens and Theed uses its aqueduct.
            self.shade(0)
            return
        banner = self.sign(['PIER 07', 'HEKLA', 'TIBANNA'][n-2], '131b24' if n == 2 else ink, white)
        m = self.model(0)
        metal = self.tex([2, 4, 9, 10, 14][n])
        for side in (-1, 1):
            x = side*3120
            m.box(x-440, x+440, -1200, 5630, -450, 450, metal, taper=.72)
            m.box(x-580, x+580, 3700, 5150, -600, 600, metal)
            m.box(x-390, x+390, 3960, 4860, -635, -605, colour=rgb(ink), lit=False)
        m.box(-3350, 3350, 3750, 5070, -405, 395, metal)
        m.face([(-2710, 5110, -440), (2710, 5110, -440), (2710, 3780, -440), (-2710, 3780, -440)], banner, lit=False)
        self.shade(0)

    def deck(self, tex, depth, colour=1):
        # Build from the actual front/back edges, including the second
        # routes. A sampled strip would bridge the jumps and cut across
        # the racing surface where the camber changes quickly.
        for i, sec in enumerate(self.r.sections):
            if i % 6 == 0 or (i and self.r.sections[i-1].next != i):
                m = self.t.model('deck%d' % i)
            a, b = sec.front, sec.back
            for side in (-1, 1):
                x, y = a.at(side, 0, -depth), b.at(side, 0, -depth)
                m.face([x, y, b.mid-b.up*depth, a.mid-a.up*depth], tex, both=True, colour=colour)
                if side == 1 or not sec.left_open:
                    m.face([a.at(side, 0, -20), b.at(side, 0, -20), y, x],
                           tex, both=True, colour=colour)

    def beacons(self, a, b, spacing, height, side, colour='ffba56'):
        lamp = self.t.texture('bulb%d' % len(self.t.models), canvas(16, 16, colour))
        for at in self.row(a, b, spacing):
            m = self.model(at, side*2490, radius=210, upright=False)
            if m:
                m.box(-65, 65, -500, height-640, -65, 65, self.tex(1), sides='lrfbu')
                m.box(-105, 105, height-640, height, -94, 94, lamp, lit=False)

    def circle(self, model, radius, period, phase=0, bank=12):
        """A banked orbit with the nose tangent to the path, including at the loop seam."""
        keys = []
        for i in range(17):
            a = i*np.pi/8
            p = model.place + radius*np.array([np.sin(a), 0, np.cos(a)])
            keys.append((round(period*i/16), p, (90+i*22.5, 0, bank)))
        self.t.motion.keys(model, keys, phase=phase)
