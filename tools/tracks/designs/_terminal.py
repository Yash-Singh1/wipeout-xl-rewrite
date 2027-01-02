"""What the three designs for XL's unfinished circuit share: the road's
markings and pads, its terrain, and shapes fitted to its cross sections.

The disc's road is kept as it is. A place is a section number:

    262-9    start straight, heading north
    10-20    left-hand sweep
    21-36    chicanes
    37-48    straight, rising gently
    49-95    wide S-bends, climbing
    96-120   steep climb, with a tall hall at 99-108
    121-136  summit bend, tall at 121-132
    136      the drop, 35,000 down to 137
    137-201  long straight south, with halls at 157-163, 169-173, 180-184
    203      the leap, 65,000 across to 204
    204-232  straight south and two kinks
    233-261  wide bend back to the start

Each section has a low wall and a high wall a side, and nearly all have a
roof. Clearing those faces opens the view; the walls still hold the ships.
"""
from functools import lru_cache
import math
from pathlib import Path
import numpy as np
from PIL import Image

from kit import Light, Model, Track, place, roads, sky, strut, unit, V
from kit.disc import DiscRoad, unused
from kit.layout import JUMP, ease
from kit.mesh import Polygon
from kit.paint import canvas, grain, halo, mix, noise, on_wall, rgb, written
from . import _race

ART = Path(__file__).resolve().parents[1] / 'art'
COUNT = 269
START = 12
DROP, LEAP = 136, 203
HALLS = ((99, 108), (121, 132), (157, 163), (169, 173), (180, 184))
# The middle of the southern bend and of the summit bend.
SOUTH = V(0, 0, -166000)
SUMMIT = V(-11000, 42000, 234000)

# name, text, class, road, accent, white, seconds
COURSES = [
    ('MOJAVE TERMINAL', 'CALIFORNIA  ROGERS DRY LAKE', 2, '7a716a', 'f26a1b', 'f4ecd8', (22, 22, 24)),
    ('TRITON DEEP', 'PACIFIC  KURIL TRENCH', 1, '4a5560', 'ffc21a', 'd8f4f0', (27, 25, 28)),
    ('ISFJORDEN', 'SVALBARD  POLAR STATION', 3, '6a7084', 'e8352c', 'e6f2ff', (21, 21, 23)),
]
LIGHTS = [
    ((-.62, .55, -.45), (1.12, .96, .76), (.50, .54, .62), (.42, .32, .24)),
    ((.25, .95, .2), (.5, .68, .76), (.32, .48, .58), (.14, .24, .32)),
    ((.5, .6, .6), (.52, .62, .86), (.42, .48, .68), (.20, .22, .34)),
]
BOOSTS = 'l18 r37 l41 b53 r66 l79 r85 l96 r106 l116 r152 l156 r165 l176 r187 l193 r212 l231 r246 l253'
ITEMS = (16, 44, 61, 91, 103, 128, 160, 171, 182, 197, 214, 239)
STRIP = (142, 149)
GATES = (105, 192)


def span(a, b):
    """Section numbers from a to b, both included."""
    return [(a + k) % COUNT for k in range((b - a) % COUNT + 1)]


# ---- pictures ----

@lru_cache(None)
def _sheet(name):
    with Image.open(ART / name) as source:
        return source.convert('RGB')


def material(i, w=64, h=None):
    """A surface of the second atlas; numbers from 100 are the first atlas's."""
    if i >= 100:
        return resize(_race.material(i - 100, 128), w, h or w)
    source = _sheet('surfaces2.jpg')
    x, y, c = i % 4, i // 4, source.width / 4
    return np.asarray(source.crop((x*c+6, y*c+6, (x+1)*c-6, (y+1)*c-6))
                      .resize((w, h or w), Image.Resampling.LANCZOS), float) / 255


def resize(p, w=128, h=128):
    im = Image.fromarray((np.clip(p, 0, 1) * 255).astype(np.uint8))
    return np.asarray(im.resize((w, h), Image.Resampling.LANCZOS), float) / 255


def repeat(p, across=1, down=1):
    return np.tile(p, (down, across, 1))


def tint(p, colour, amount=1., contrast=1.):
    """A picture's light and shade in one colour."""
    lum = p.mean(2, keepdims=True)
    lum = 1 + (lum / max(lum.mean(), .01) - 1) * contrast
    c = rgb(colour) if isinstance(colour, str) else np.asarray(colour)
    return np.clip(mix(p, c * lum, amount), 0, 1)


def horizon(t, row, low, high, roll=0, gain=(1, 1, 1), extend=64, below=None, zenith=None):
    source = _sheet('horizons2.jpg')
    strip = source.crop((0, row*240+2, 1280, (row+1)*240-2))
    img = np.asarray(strip.resize((1344, 192), Image.Resampling.LANCZOS), float) / 255 * gain
    img[:, :64] = mix(img[:, -64:], img[:, :64], np.linspace(0, 1, 64)[None, :, None])
    img = np.roll(img[:, :1280], roll, axis=1)
    blend = np.linspace(0, 1, extend)[:, None, None]
    cap = img[:8].mean((0, 1))
    upper = img[:extend][::-1]*blend**2 + cap*(1-blend**2)
    img = np.concatenate([upper, img])
    slope = math.tan(math.radians(high))
    high = math.degrees(math.atan(slope + (slope - math.tan(math.radians(low))) * extend / 192))
    sky.panorama(t, lambda *args: img, low, high, columns=20, rows=len(img)//64, below=below, zenith=zenith)


# ---- tiles ----

def wall(t, name, picture, alpha=None, right=False):
    """A wall tile from a picture drawn upright, in the wall's own proportions."""
    turn = lambda p: on_wall(p, right)
    a = None if alpha is None else turn(resize(np.repeat(np.asarray(alpha, float)[..., None], 3, 2)))[..., 0]
    return t.tile(name, turn(resize(picture)), a)


def floor(t, name, picture, alpha=None):
    a = None if alpha is None else resize(np.repeat(np.asarray(alpha, float)[..., None], 3, 2))[..., 0]
    return t.tile(name, resize(picture), a)


def road_art(t, n, plates=2, drift=None):
    """The same set of markings every concept course has. Sections here are
    twice as long, so each tile holds two of the usual marks."""
    base, ink, white = COURSES[n][3:6]
    y, x = np.mgrid[:256, :128]
    surf = repeat(roads.surface(base, 417+n, plates=plates, streaks=.3, clouds=.22, speck=.1), 1, 2)
    surf = surf * (.62 + .38*np.minimum(x/30, 1))[..., None]
    if drift is not None:
        edge = noise(128, 256, 24, 60+n, 3, (1, 2))
        surf = mix(surf, drift, np.clip((30 - x)/22 + (edge-.5)*2.2, 0, .85))
    v = y % 128
    margin = [(x < 24) & ((v - x*.9) % 64 < 34),
              (x < 26) & (np.hypot(x, v-64) < 24) & (np.hypot(x, v-64) > 13),
              (x < 26) & (abs((v % 64)-32) < 26-x)][n]
    marked = mix(surf, ink, roads_worn(margin, 8)*.94)
    marked[:, 2:5] = rgb(white)*.83
    floor(t, 'road', marked)
    floor(t, 'clean', surf)
    floor(t, 'dash', mix(marked, white, roads_worn((x > 122) & (v < 80), 5)))
    floor(t, 'apex', mix(marked, white, roads_worn((x > 24) & (abs(v-101+.72*x) < 11), 14)*.66))
    pair = lambda p: np.concatenate([p, p])
    plain = roads.surface(base, 417+n, plates=plates)
    floor(t, 'grid', np.concatenate([roads.grid(plain, white, ink, 3), plain]))
    floor(t, 'start', pair(roads.start(white, '171518', 8)))
    floor(t, 'speed', pair(roads.speed_pad(2)))
    floor(t, 'weapon', pair(roads.weapon_pad(7)))
    floor(t, 'pit', pair(roads.pit(3)))
    t.tile('air', canvas(128, 128, '000000'), np.zeros((128, 128)))
    r = t.road
    for i, sec in enumerate(r.sections):
        turn = r.turn(i, 1)
        tile = 'apex' if abs(turn) > .16 and i % 2 == 0 else ['road', 'dash', 'road', 'clean'][i % 4]
        sec.tiles = [tile]*2
        for side in (-1, 1):
            sec.walls[side][1].tile = 'air'
        if sec.roof:
            sec.roof.tile = 'air'


def roads_worn(shape, seed):
    return np.concatenate([roads.worn(shape[k:k+128].astype(float), seed+k, .4) for k in range(0, len(shape), 128)])


def pads(r, ships=12):
    for pad in BOOSTS.split():
        r.speed(int(pad[1:]), pad[0])
    for k, i in enumerate(ITEMS):
        r.weapon(i, 'b' if i == 171 else 'lr'[k % 2])
    r.repair_strip(*STRIP)
    # The game lines the ships up a section apart here (ships.c), these sections being twice the usual length.
    r.sections[r.start].tiles = ['start']*2
    for k in range(ships):
        r.sections[(r.start-1-k) % COUNT].tiles[k & 1] = 'grid'


def rail(p, ink, white, foot=True):
    """The banded barrier every course has along its low walls."""
    p = p.copy()
    h = len(p)
    p[:h//10] = rgb(white)*.85
    p[h//8:h//4] = rgb(ink)*.92
    if foot:
        p[h*4//5:] *= .45
    return p


def guide(p, colour):
    """Chevrons pointing along the road, for the outside of a bend."""
    h, w = p.shape[:2]
    y, x = np.mgrid[:h, :w]
    period = h*1.1
    chevron = ((x + abs(y-h/2)*.8) % period < period*.45) & (y > h*.14) & (y < h*.86)
    return mix(p*.55, colour, chevron*.95)


def glazing(w, h, colour, panes=3, bar=10, edge=8, accent=None, slant=0, rows=1):
    """A window frame and its alpha, drawn upright."""
    y, x = np.mgrid[:h, :w]
    u = (x + (y-h/2)*slant) % (w/panes)
    v = y % (h/rows)
    solid = (u < bar/2) | (u > w/panes-bar/2) | (v < edge/2) | (v > h/rows-edge/2) | (y < edge) | (y >= h-edge)
    p = grain(canvas(w, h, colour) * (.8+.3*noise(w, h, 24, 5)[..., None]), .06)
    p = p * (.75+.35*(1-y/h))[..., None]
    if accent:
        p[(y >= h-edge) & (y < h-edge+max(3, edge//3))] = rgb(accent)
    return p, solid


# ---- shapes ----

def facing(m, points, toward, texture=None, colour=1., **kw):
    """A face turned to look toward a point."""
    points = [np.asarray(p, float) for p in points]
    normal = np.cross(points[1]-points[0], points[2]-points[0])
    if normal @ (np.asarray(toward, float) - np.mean(points, 0)) < 0:
        order = [1, 0, 3, 2] if len(points) == 4 else [0, 2, 1]
        points = [points[k] for k in order]
        if 'uv' in kw and kw['uv'] is not None:
            kw['uv'] = [kw['uv'][k] for k in order]
        c = np.asarray(colour, float)
        if c.ndim == 2:
            colour = c[order]
    return m.face(points, texture, colour=colour, **kw)


def bulb(m, at, tex, r=900, colour=1., cross=True):
    x, y, z = at
    m.face([(x-r, y+r, z), (x+r, y+r, z), (x+r, y-r, z), (x-r, y-r, z)], tex, colour=colour, both=True, lit=False, glow=True)
    if cross:
        m.face([(x, y+r, z-r), (x, y+r, z+r), (x, y-r, z+r), (x, y-r, z-r)], tex, colour=colour, both=True, lit=False, glow=True)


def card(m, at, w, h, tex, colour=1., cross=True, lit=True, glow=False):
    """An upright picture standing on a point."""
    x, y, z = at
    kw = dict(colour=colour, both=True, lit=lit and not glow, glow=glow)
    m.face([(x-w/2, y+h, z), (x+w/2, y+h, z), (x+w/2, y, z), (x-w/2, y, z)], tex, **kw)
    if cross:
        m.face([(x, y+h, z-w/2), (x, y+h, z+w/2), (x, y, z+w/2), (x, y, z-w/2)], tex, **kw)


def board(m, x0, x1, y0, y1, z, tex, colour=1.):
    """A sign facing back down the road."""
    m.face([(x0, y1, z), (x1, y1, z), (x1, y0, z), (x0, y0, z)], tex, colour=colour, lit=False)


def crag(m, r, h, tex, rng, sides=7, levels=((1, 0), (.8, .5), (.55, 1)), rough=.22, cap=None, colour=1., around=None):
    """A rock: a lumpy lathe from (share of r, share of h) levels."""
    ang = (np.arange(sides) + rng.uniform(-.25, .25, sides)) * 2*math.pi/sides
    base = rng.uniform(1-rough, 1+rough, sides)
    rings = []
    for k, (f, g) in enumerate(levels):
        jit = base * rng.uniform(1-rough/2, 1+rough/2, sides)
        lift = rng.uniform(-.06, .06, sides) * h if k else np.zeros(sides)
        rings.append([V(r*f*j*math.sin(a), h*g+l, r*f*j*math.cos(a)) for a, j, l in zip(ang, jit, lift)])
    for k in range(len(rings)-1):
        c = colour[k] if isinstance(colour, list) else colour
        use = tex[k] if isinstance(tex, list) else tex
        for i in range(sides):
            j = (i+1) % sides
            q = [rings[k+1][j], rings[k+1][i], rings[k][i], rings[k][j]]
            if around:
                m.tiled(q, use, np.linalg.norm(q[2]-q[3]), np.linalg.norm(q[0]-q[3]), around, c)
            else:
                m.face(q, use, colour=c)
    top = np.mean(rings[-1], 0) + V(0, h*.03, 0)
    for i in range(sides):
        m.face([top, rings[-1][i], rings[-1][(i+1) % sides]], cap or (tex[-1] if isinstance(tex, list) else tex),
               [(0.5, 0), (1, 1), (0, 1)], colour=colour[-1] if isinstance(colour, list) else colour)


def hoop(m, r, thick, depth, tex, n=12, colour=1., lit=True, glow=False, arc=(0, 360)):
    """A ring about the z axis of the model's space."""
    P = lambda a, q, z: V(q*math.cos(a), q*math.sin(a), z)
    angles = np.radians(np.linspace(*arc, n+1))
    for k, (a, b) in enumerate(zip(angles, angles[1:])):
        c = colour[k % len(colour)] if isinstance(colour, list) else colour
        kw = dict(colour=c, both=True, lit=lit and not glow, glow=glow)
        for z in ((-depth/2, depth/2) if depth else (0,)):
            m.face([P(a, r+thick, z), P(b, r+thick, z), P(b, r, z), P(a, r, z)], tex, **kw)
        if depth:
            m.face([P(a, r, -depth/2), P(b, r, -depth/2), P(b, r, depth/2), P(a, r, depth/2)], tex, **kw)
            m.face([P(a, r+thick, -depth/2), P(b, r+thick, -depth/2), P(b, r+thick, depth/2), P(a, r+thick, depth/2)], tex, **kw)


def crossing(r, lip, f):
    """Where the game carries a ship over a gap (game/src/portnew.c), and its heading there."""
    a, b = r.sections[lip], r.sections[lip+1]
    start = a.front.mid + a.front.up*300
    end = b.back.mid + (b.front.mid-b.back.mid)*.6 + b.back.up*300
    gap = end-start
    length = np.linalg.norm(gap)
    reach = min(length*.6, math.hypot(gap[0], gap[2])*.9)

    def at(u):
        v, w = 1-u, u*u*(3-2*u)
        return start + w*gap + u*v*(v*a.heading*reach - u*b.heading*reach)
    return at(f), unit(at(min(1, f+.01)) - at(max(0, f-.01)))


def pieces(p, most=16000):
    """Cuts a long quad down, so that no model reaches too far from its middle."""
    if len(p.points) != 4:
        return [p]
    a, b, c, d = p.points
    n = max(1, math.ceil(max(np.linalg.norm(b-a), np.linalg.norm(c-d))/most))
    k = max(1, math.ceil(max(np.linalg.norm(d-a), np.linalg.norm(c-b))/most))
    if n*k <= 1:
        return [p]
    def at(q, u, v):
        q = [np.asarray(x, float) for x in q]
        return (q[0]*(1-u)+q[1]*u)*(1-v) + (q[3]*(1-u)+q[2]*u)*v
    out = []
    for i in range(n):
        for j in range(k):
            uv = [(i/n, j/k), ((i+1)/n, j/k), ((i+1)/n, (j+1)/k), (i/n, (j+1)/k)]
            out.append(Polygon([at(p.points, *w) for w in uv], p.texture, [tuple(at(p.uv, *w)) for w in uv],
                               np.array([at(p.colours, *w) for w in uv]), p.both, p.glow))
    return out


class Site:
    """A design in the making. Static scenery goes into one scratch model
    and is cut into pieces the game can hold when the design is done."""

    def __init__(self, n, plates=2, drift=None):
        name, text, speed, base, accent, white, seconds = COURSES[n]
        self.n = n
        self.r = DiscRoad(unused(), START)
        self.r.gates = GATES
        self.t = t = Track(name, ['mojave', 'triton', 'isfjorden'][n], speed, 5+n, self.r, Light(*LIGHTS[n]))
        t.text, t.seconds = text, seconds
        t.menu_colours = (rgb(base), rgb(accent)*.75, rgb(white), (1, .92, .2))
        self.ink, self.white = accent, white
        self.clear = place.Clear(self.r)
        self.rng = np.random.default_rng(4400+n)
        self.textures = {}
        self.static = Model('static', t.light)
        self.closed = set()
        self.taken = []
        self.flight = np.array([crossing(self.r, lip, f)[0] for lip in (DROP, LEAP) for f in np.linspace(0, 1, 40)])
        road_art(t, n, plates, drift)
        self._terrain()

    # ---- textures ----

    def tex(self, i, size=64):
        if i not in self.textures:
            self.textures[i] = self.t.texture('mat%d' % i, material(i, size))
        return self.textures[i]

    def glow(self, name, colour, power=2.4, flash=None, size=32):
        tex = self.t.texture(name, halo(size, colour, power=power), kind='glow', own=bool(flash))
        if flash:
            self.t.motion.flash(tex, *flash)
        return tex

    def sign(self, label, paper, ink, slant=.18, w=128, h=32):
        p = canvas(w, h, paper)
        p[:2] = p[-2:] = rgb(ink)*.8
        p = mix(p, ink, written(w, h, label, height=h*.56, weight=1.14, slant=slant))
        return self.t.texture(label, grain(p, .06))

    def flat(self, name, colour):
        return self.t.texture(name, canvas(16, 16, colour))

    # ---- the road's own faces ----

    def skin(self, a, b, low=None, high=None, roof=None, sides=(-1, 1)):
        """Tiles for a stretch. Each is a name, a list to repeat, or f(i, side)."""
        def pick(v, k, i, side):
            if callable(v):
                return v(i, side)
            return v[k % len(v)] if isinstance(v, (list, tuple)) else v
        for k, i in enumerate(span(a, b)):
            sec = self.r.sections[i]
            for side in sides:
                for face, v in zip(sec.walls[side], (low, high)):
                    if v is not None:
                        face.tile = pick(v, k, i, side)
            if roof is not None and sec.roof:
                sec.roof.tile = pick(roof, k, i, 0)

    def tunnel(self, a, b, high, roof, light=.55, tint_=(1, 1, 1), every=3, bright=1.0):
        """Enclose a stretch, lit in bands."""
        self.skin(a, b, high=high, roof=roof)
        for k, i in enumerate(span(a, b)):
            sec = self.r.sections[i]
            self.closed.add(i)
            v = bright if k % every == 0 else light
            sec.light, sec.tint = v, tint_
            for face in (sec.walls[-1][1], sec.walls[1][1], sec.roof):
                if face:
                    face.colour = np.asarray(tint_)*v

    def surface(self, a, b, tile):
        for i in span(a, b):
            self.r.sections[i].tiles = [tile]*2

    def shade(self, i, dim=.55, length=1):
        for k in range(length):
            self.r.sections[(i+k) % COUNT].light *= dim

    def guides(self, name='guide', limit=.36):
        for i, sec in enumerate(self.r.sections):
            turn = self.r.turn(i, 3)
            if abs(turn) > limit and i not in (135, 136, 137, 202, 203):
                sec.walls[-1 if turn > 0 else 1][0].tile = name

    # ---- places ----

    def line(self, i):
        return self.r.sections[i % COUNT].back

    def half(self, i):
        l = self.line(i)
        return np.linalg.norm(l.right-l.left)/2

    def mid(self, i):
        """How far right of the centre line the middle of the road is."""
        l = self.line(i)
        return ((l.left+l.right)/2-l.mid) @ l.out

    def top(self, i):
        l = self.line(i)
        return max((l.ring[0]-l.mid) @ l.up, (l.ring[6]-l.mid) @ l.up)

    def reach(self, i):
        """How far out from the middle the walls go."""
        l = self.line(i)
        return max(abs((p-l.mid) @ l.out) for p in l.ring)

    def at(self, i, side=0., up=0.):
        return place.frame(self.r, i, side, up)[0]

    def model(self, i, side=0., up=0., radius=0, upright=True, name=None):
        """A model in the road's frame. With a name it can move."""
        frame = place.frame(self.r, i, side, up, upright=upright)
        if radius and not self.free(frame[0], radius):
            return None
        m = self.t.model(name, pivot=frame[0]) if name else self.static
        return m.frame(*frame)

    def world(self, at, heading=0., scale=1., name=None, **kw):
        m = self.t.model(name, pivot=np.array(at, float)) if name else self.static
        return m.move(at, heading, scale, **kw)

    def free(self, p, radius, claim=True):
        x, _, z = p
        if self.clear.edge(x, z) < radius:
            return False
        if np.hypot(self.flight[:, 0]-x, self.flight[:, 2]-z).min() < radius+3500:
            return False
        if any(math.hypot(x-a, z-b) < (radius+c)*.8 for a, b, c in self.taken):
            return False
        if claim:
            self.taken.append((x, z, radius))
        return True

    def spot(self, i, side, out, radius, drop=0.):
        """A model on the ground beside the road, `out` beyond its edge,
        with +z along the road. None where there is no room."""
        p, x, y, z = place.frame(self.r, i, side*(self.half(int(i))+out))
        if not self.free(p, radius):
            return None
        p = V(p[0], self.ground(p[0], p[2])-drop, p[2])
        return self.static.frame(p, x, y, z)

    def scatter(self, count, box, radius, make, tries=12):
        """make(model, k) at random free places in (x0, x1, z0, z1)."""
        x0, x1, z0, z1 = box
        k = 0
        for _ in range(count*tries):
            if k == count:
                break
            x, z = self.rng.uniform(x0, x1), self.rng.uniform(z0, z1)
            if self.free((x, 0, z), radius):
                make(self.static.move((x, self.ground(x, z), z), self.rng.uniform(0, 360)), k)
                k += 1

    def depth(self, m):
        """How far below a model's origin the ground is (negative)."""
        return min(-400, self.ground(m.place[0], m.place[2]) - m.place[1] - 600)

    # ---- terrain ----

    def _terrain(self):
        S = self.r.sections
        self.low = np.array([S[i].centre for i in [*range(137, 204), *range(204, 269), *range(0, 50)]])
        high = np.array([S[i].centre for i in range(40, 137)])
        climb = high[:89]
        self.ridge_z, self.ridge_x = climb[:, 2], climb[:, 0]
        self.crest_z = np.arange(-20000, 256000, 4000.)
        self.crest_h = np.array([high[np.abs(high[:, 2]-z) < 9000, 1].min() if (np.abs(high[:, 2]-z) < 9000).any() else 0
                                 for z in self.crest_z])
        self.crest_h[self.crest_z > 240000] = 42000
        self.relief, self.gorge, self.base = 1., 14000., -900.
        self.lift = None

    def ground(self, x, z):
        """A plain under the low road, a ridge carrying the climb, a cliff
        behind the drop and a gorge under the leap."""
        h = self.base + self.relief*(500*math.sin(x/9000+z/13000) + 350*math.sin(z/5100-x/7000))
        if self.lift:
            h += self.lift(x, z)
        # The ridge follows the climb and runs on north and east.
        zc = min(max(z, self.ridge_z[0]), 249000)
        top = np.interp(zc, self.crest_z, self.crest_h) - 1500
        west = np.interp(zc, self.ridge_z, self.ridge_x) - 9000
        east = ease((x-west+9000)/9000)
        # The cliff under the lip: the summit plateau ends just south of it.
        north = ease((z-236000)/6000)
        inside = max(east, north)
        if top > self.base:
            h = max(h, self.base + (top-self.base)*inside)
        # Keep the low road's valley open.
        d = np.hypot(self.low[:, 0]-x, self.low[:, 2]-z)
        k = int(d.argmin())
        if d[k] < 16000 and z < 229000:
            h = min(h, self.low[k, 1]-900 + max(0, d[k]-6000)*3.2)
        # The gorge.
        g = ease((1-abs(z+28000)/30000)*3) * ease((-x-2000)/14000)
        return h - self.gorge*g

    def terrain(self, tex, steep, cell=7000, x=(-84000, 84000), z=(-245000, 294000), colour=1., slope=.8, skirt=None):
        """tex and steep: a texture or f(x, z)."""
        nx, nz = (x[1]-x[0])//cell, (z[1]-z[0])//cell
        grid = np.zeros((nx+1, nz+1))
        for i in range(nx+1):
            for j in range(nz+1):
                px, pz = x[0]+i*cell, z[0]+j*cell
                y = self.ground(px, pz)
                d = np.hypot(self.clear.mids[:, 0]-px, self.clear.mids[:, 2]-pz) - self.clear.half
                near = d < cell*1.05
                if near.any():
                    y = min(y, self.clear.mids[near, 1].min()-700)
                grid[i, j] = y
        self.grid = (x[0], z[0], cell, grid)
        m = self.static.move()
        # A coarse skirt carries the land out toward the horizon.
        rim = [(i, 0) for i in range(0, nx, 4)] + [(nx, j) for j in range(0, nz, 4)] + \
              [(i, nz) for i in range(nx, 0, -4)] + [(0, j) for j in range(nz, 0, -4)]
        rim.append(rim[0])
        def outer(i, j, d):
            px, pz = x[0]+i*cell, z[0]+j*cell
            ox = -d if i == 0 else d if i == nx else 0
            oz = -d if j == 0 else d if j == nz else 0
            return V(px+ox, max(self.base-1500, grid[i, j]-d*.25) if d else grid[i, j], pz+oz)
        for (i, j), (k, l) in zip(rim, rim[1:]):
            for d0, d1 in ((0, 20000), (20000, 40000), (40000, 60000)):
                q = [outer(i, j, d1), outer(k, l, d1), outer(k, l, d0), outer(i, j, d0)]
                c = np.mean(q, 0)
                use = skirt or (tex(c[0], c[2]) if callable(tex) else tex)
                facing(m, q, c+V(0, 1e5, 0), use, colour(c[0], c[2]) if callable(colour) else colour)
        for i in range(nx):
            for j in range(nz):
                px, pz = x[0]+i*cell, z[0]+j*cell
                q = [V(px, grid[i, j+1], pz+cell), V(px+cell, grid[i+1, j+1], pz+cell),
                     V(px+cell, grid[i+1, j], pz), V(px, grid[i, j], pz)]
                rise = np.ptp([p[1] for p in q])
                use = steep if rise > cell*slope else tex
                use = use(px+cell/2, pz+cell/2) if callable(use) else use
                c = colour(px, pz) if callable(colour) else colour
                if rise > cell*1.6:
                    m.tiled(q, use, cell, rise, cell, c)
                else:
                    m.face(q, use, colour=c)

    def floor_at(self, x, z):
        x0, z0, cell, g = self.grid
        u, v = np.clip((x-x0)/cell, 0, g.shape[0]-1.001), np.clip((z-z0)/cell, 0, g.shape[1]-1.001)
        i, j = int(u), int(v)
        u, v = u-i, v-j
        return (g[i, j]*(1-u)+g[i+1, j]*u)*(1-v) + (g[i, j+1]*(1-u)+g[i+1, j+1]*u)*v

    # ---- along the road ----

    def lines(self, a, b):
        idx = span(a, b)
        return [self.r.sections[i].back for i in idx] + [self.r.sections[idx[-1]].front]

    def deck(self, tex, depth=900, colour=1., piers=None, every=3, pier=700):
        """The body under the road and the backs of its low walls."""
        m = self.static.move()
        down = V(0, depth, 0)
        for i, sec in enumerate(self.r.sections):
            a, b = sec.back, sec.front
            ra, rb = a.ring, b.ring
            foot = lambda r, knee, edge: V(r[knee][0], r[edge][1], r[knee][2]) - down
            for knee, edge, side in ((1, 2, -1), (5, 4, 1)):
                facing(m, [ra[knee], rb[knee], foot(rb, knee, edge), foot(ra, knee, edge)],
                       sec.centre + a.out*side*9000, tex, colour)
            facing(m, [foot(ra, 1, 2), foot(rb, 1, 2), foot(rb, 5, 4), foot(ra, 5, 4)], sec.centre-V(0, 9000, 0), tex, colour)
            if sec.flags & JUMP or self.r.sections[sec.prev].flags & JUMP:
                l, s = (b, 1) if sec.flags & JUMP else (a, -1)
                r = l.ring
                m.face([r[2], r[4], foot(r, 5, 4), foot(r, 1, 2)], tex, colour=colour, both=True)
            if piers is not None and i % every == 0 and hasattr(self, 'grid'):
                g = self.floor_at(a.mid[0], a.mid[2]) - a.mid[1]
                if g < -depth-900:
                    p = self.model(i)
                    w = self.half(i)*.6
                    p.box(-w, w, g-1500, -depth+100, -pier, pier, piers, tile=(4000, 5000), sides='lrfb', taper=1.25)
                    m = self.static.move()

    def shell(self, a, b, tex, grow=250, colour=1., roof=None):
        """The outside of an enclosed stretch."""
        m = self.static.move()
        for i in span(a, b):
            sec = self.r.sections[i]
            A, B = self.grown(sec.back, grow), self.grown(sec.front, grow)
            mid = sec.centre + sec.back.up*700
            for k, j in ((1, 0), (0, 6), (6, 5)):
                q = [A[k], B[k], B[j], A[j]]
                facing(m, q, 2*np.mean(q, 0)-mid, (roof or tex) if k == 0 else tex, colour)

    def grown(self, l, grow):
        c = l.mid + l.up*500
        return [p + unit(p-c)*grow for p in l.ring]

    def portal(self, i, tex, thick=900, depth=1200, colour=1., front=False):
        """A heavy frame round the mouth of a tunnel."""
        sec = self.r.sections[i]
        l = sec.front if front else sec.back
        A, B = self.grown(l, 80), self.grown(l, 80+thick)
        f = sec.heading*depth/2
        m = self.static.move()
        for k, j in ((2, 1), (1, 0), (0, 6), (6, 5), (5, 4)):
            for s in (-1, 1):
                m.face([B[k]+f*s, B[j]+f*s, A[j]+f*s, A[k]+f*s], tex, colour=colour, both=True)
            m.face([B[k]-f, B[j]-f, B[j]+f, B[k]+f], tex, colour=colour, both=True)

    def arch(self, i, tex, high=4500, size=400, out=900, n=8, colour=1., lit=True, square=False):
        """A frame over the road, clear of its walls."""
        m = self.model(i, self.mid(i), upright=False)
        w = max(abs((p-self.line(i).mid) @ self.line(i).out - self.mid(i)) for p in self.line(i).ring)+out
        if square:
            pts = [(-w, -600, 0), (-w, high*.7, 0), (-w*.7, high, 0), (w*.7, high, 0), (w, high*.7, 0), (w, -600, 0)]
        else:
            pts = [(w*math.cos(a), -600+(high+600)*math.sin(a), 0) for a in np.linspace(math.pi, 0, n+1)]
        for k, (p, q) in enumerate(zip(pts, pts[1:])):
            strut(m, p, q, size-10*(k % 2), tex, colour, lit=lit)
        return m

    def ribs(self, idx, tex, size=260, grow=250, colour=1., lit=True, full=True):
        """Hoops over the road on the line of its walls."""
        m = self.static.move()
        for i in idx:
            R = self.grown(self.line(i), grow+size/2)
            path = [R[1], R[0], R[6], R[5]] if full else [R[0], R[6]]
            for k, (p, q) in enumerate(zip(path, path[1:])):
                strut(m, p, q, size-12*(k % 2), tex, colour, lit=lit)

    def follow(self, a, b, side, shape, tex, colour=1., both=False, lit=True, glow=False, step=1, level=True):
        """A band beside the road. shape(k, i) gives (out from the walls, up) points
        from the road outward; tex one or one a strip."""
        m = self.static.move()
        idx = span(a, b)
        ls = self.lines(a, b)
        pick = list(range(0, len(ls), step))
        if pick[-1] != len(ls)-1:
            pick.append(len(ls)-1)
        rows = []
        for k, n in enumerate(pick):
            l = ls[n]
            out = unit(V(l.out[0], 0, l.out[2]))*side if level else l.out*side
            up = V(0, 1, 0) if level else l.up
            edge = max((p-l.mid) @ l.out*side for p in l.ring)
            rows.append([l.mid + out*(edge+o) + up*h for o, h in shape(k, idx[min(n, len(idx)-1)])])
        for k in range(len(rows)-1):
            A, B = rows[k], rows[k+1]
            for j in range(len(A)-1):
                use = tex[j] if isinstance(tex, (list, tuple)) else tex
                if use is None and isinstance(tex, (list, tuple)):
                    continue
                q = [B[j+1], A[j+1], A[j], B[j]] if side > 0 else [A[j+1], B[j+1], B[j], A[j]]
                c = colour(k, j) if callable(colour) else colour
                m.face(q, use, colour=c, both=both, lit=lit and not glow, glow=glow)
        return rows

    def bank(self, a, b, side, tex, top=None, out=2500, high=5000, back=9000, rough=.3, colour=1., foot=-3000, step=1):
        """A wall of rock beside the road, tapering into the ground at both ends."""
        n = len(span(a, b))//step + 1
        wob = self.rng.uniform(-1, 1, (n+2, 3))

        def shape(k, i):
            e = min(1, (min(k, n-1-k)+.3)/2.5)
            h = high*e*(1+rough*wob[k, 0]) - 800*(1-e)
            o = out*(1+.4*wob[k, 1]) + (1-e)*1500
            return [(-200, -700), (o, -500), (o+700+500*wob[k, 2], h*.55), (o+1800, h), (o+back*.6, h*.9), (o+back, foot)]
        return self.follow(a, b, side, shape, [top or tex, tex, tex, top or tex, tex], colour, both=True, step=step)

    def vault(self, a, b, shape, tex, colour=.8, lit=False, rough=0, ends=None, ribs=None, every=2, size=400):
        """A hall over the road. shape: (out from the walls, up) from the right
        foot to the crown; the last point's out is ignored and sits on the middle."""
        m = self.static.move()
        ls = self.lines(a, b)
        rows = []
        for k, l in enumerate(ls):
            out = unit(V(l.out[0], 0, l.out[2]))
            edge = max(abs((p-l.mid) @ l.out) for p in l.ring)
            half = []
            for side in (1, -1):
                pts = []
                for j, (o, h) in enumerate(shape[:-1]):
                    w = rough*math.sin(k*1.7+j*2.3+side)
                    pts.append(l.mid + out*side*(edge+o+w) + V(0, h+w*.6*(j > 0), 0))
                half.append(pts)
            crown = l.mid + V(0, shape[-1][1]+rough*.5*math.sin(k*2.1), 0)
            rows.append(half[0] + [crown] + half[1][::-1])
        n = len(shape)-1
        for k in range(len(rows)-1):
            for j in range(2*n):
                q = [rows[k][j], rows[k+1][j], rows[k+1][j+1], rows[k][j+1]]
                jj = j if j < n else 2*n-1-j
                use = tex[jj] if isinstance(tex, (list, tuple)) else tex
                if use is None:
                    continue
                c = colour(k, jj) if callable(colour) else colour
                facing(m, q, ls[k].mid+V(0, 1000, 0), use, c, lit=lit, both=True)
        if ribs is not None:
            for k in range(0, len(rows), every):
                c = ls[k].mid + V(0, 800, 0)
                inner = [p + unit(c-p)*size*.6 for p in rows[k]]
                for j, (p, q) in enumerate(zip(inner, inner[1:])):
                    strut(m, p, q, size-12*(j % 2), ribs)
        if ends is not None:
            for k in (0, len(rows)-1):
                self.bulkhead(ls[k], shape, ends, 1. if lit else .85, lit)
        return rows

    def bulkhead(self, l, shape, tex, colour=1., lit=True, tile=4000, door=None):
        """The end wall of a vault, in upright strips, leaving the road's opening."""
        m = self.static.move()
        out = unit(V(l.out[0], 0, l.out[2]))
        edge = max(abs((p-l.mid) @ l.out) for p in l.ring)
        xs = [edge+o for o, _ in shape[:-1]] + [0]
        hs = [h for _, h in shape]
        foot = hs[0]
        door = door or max((l.ring[0]-l.mid)[1], (l.ring[6]-l.mid)[1]) + 500
        roof = lambda x: float(np.interp(x, xs[::-1], hs[::-1]))
        cuts = sorted({0., edge+200, *[x for x in xs if x > edge+200]})
        fine = [cuts[0]]
        for c in cuts[1:]:
            n = max(1, round((c-fine[-1])/tile))
            fine += list(np.linspace(fine[-1], c, n+1)[1:])
        for side in (-1, 1):
            P = lambda x, h: l.mid + out*side*x + V(0, h, 0)
            for x0, x1 in zip(fine, fine[1:]):
                y0 = door if x1 <= edge+201 else foot
                t0, t1 = roof(x0), roof(x1)
                if max(t0, t1) <= y0:
                    continue
                n = max(1, round((max(t0, t1)-y0)/tile))
                for r in range(n):
                    a0, a1 = y0+(max(t0, y0)-y0)*r/n, y0+(max(t0, y0)-y0)*(r+1)/n
                    b0, b1 = y0+(max(t1, y0)-y0)*r/n, y0+(max(t1, y0)-y0)*(r+1)/n
                    m.face([P(x0, a1), P(x1, b1), P(x1, b0), P(x0, a0)], tex, colour=colour, both=True, lit=lit)

    def hoarding(self, i, side, tex, depth=500):
        """The back of a board on a high wall, so that it has a body from outside."""
        sec = self.r.sections[i % COUNT]
        k0, k1 = (0, 1) if side < 0 else (6, 5)
        m = self.static.move()
        F, B = [], []
        for l in (sec.back, sec.front):
            top, low = l.ring[k0], l.ring[k1]
            o = l.out*side
            F.append([top+o*40, low+o*40])
            B.append([top+o*depth+V(0, 150, 0), low+o*depth-V(0, 2500, 0)])
        (a, b), (c, d) = (F[0], F[1]), (B[0], B[1])
        for q in ([c[0], d[0], d[1], c[1]], [a[0], b[0], d[0], c[0]], [a[0], c[0], c[1], a[1]], [b[0], d[0], d[1], b[1]]):
            m.face(q, tex, both=True)

    def marker(self, lip, f, colour, glowtex, r=4600, n=16):
        """A ring of light on the way over a gap."""
        m = self.over(lip, f)
        for k in range(4):
            a = k*90+12
            hoop(m, r, 220, 260, None, n//4, colour, lit=False, arc=(a, a+66))
            c = math.radians(k*90)
            bulb(m, (r*math.cos(c), r*math.sin(c), 0), glowtex, 1100, cross=False)

    def gate(self, i, tex, banner=None, high=3600, post=500, lamp=None, span_=None):
        """A sign bridge over the road."""
        m = self.model(i)
        w = span_ or self.reach(i)+700
        y = max(high, self.top(i)+900)
        for s in (-1, 1):
            m.box(s*w-post, s*w+post, self.depth(m), y+1500, -post, post, tex, sides='lrfbt')
        m.box(-w-post-100, w+post+100, y, y+1400, -post-80, post+80, tex)
        if banner is not None:
            board(m, -2600, 2600, y+50, y+1350, -post-120, banner)
        if lamp is not None:
            for s in (-1, 1):
                bulb(m, (s*w, y+1900, 0), lamp, 800)
        self.shade(i, .6)
        return m

    def over(self, lip, f, name=None, up=500):
        """A model on the flight path over a gap, z along it."""
        p, d = crossing(self.r, lip, f)
        x = unit(np.cross(V(0, 1, 0), d))
        y = np.cross(d, x)
        at = p + y*up
        m = self.t.model(name, pivot=at) if name else self.static
        return m.frame(at, x, y, d)

    def cliff(self, tex, colour=1., width=30000, top=37500, rough=1500, cols=10, rows=6, lit=True):
        """The rock face behind the drop, under the lip."""
        m = self.static.move()
        cx = -28500
        rng = np.random.default_rng(7)
        P = [[V(cx-width+2*width*i/cols, -2000+(top+2000)*j/rows,
                229500+5500*j/rows + rng.uniform(-rough, rough)*(0 < j) + 9000*(abs(i/cols-.5)*2)**3)
              for j in range(rows+1)] for i in range(cols+1)]
        for i in range(cols):
            for j in range(rows):
                m.face([P[i][j+1], P[i+1][j+1], P[i+1][j], P[i][j]], tex, colour=colour, both=True, lit=lit)
            m.face([P[i][rows]+V(0, 1500, 12000), P[i+1][rows]+V(0, 1500, 12000), P[i+1][rows], P[i][rows]], tex, both=True, lit=lit)
        self.footing(137, 141, tex, -1, 8000)
        self.footing(198, 203, tex, 1, 3500)
        return P

    def footing(self, a, b, tex, way, spread=5000):
        """Carries a stretch of road down to the ground on both sides and at the end that faces a gap:
        way is -1 for its back, 1 for its front."""
        m = self.static.move()
        ls = self.lines(a, b)
        low = lambda p: V(p[0], min(p[1]-1500, self.floor_at(p[0], p[2])-2500), p[2])
        rows = []
        for l in ls:
            out = unit(V(l.out[0], 0, l.out[2]))
            L, R = l.ring[1]-V(0, 300, 0), l.ring[5]-V(0, 300, 0)
            rows.append([low(L-out*spread), L, R, low(R+out*spread)])
        for A, B in zip(rows, rows[1:]):
            for j in (0, 2):
                m.face([A[j], B[j], B[j+1], A[j+1]], tex, both=True)
        r, l = (rows[-1], ls[-1]) if way > 0 else (rows[0], ls[0])
        ahead = unit(np.cross(unit(V(l.out[0], 0, l.out[2])), V(0, 1, 0)))*way*spread*.6
        L, R = (V(p[0], edge[1]-500, p[2]) for p, edge in ((r[1], l.left), (r[2], l.right)))
        e = [low(L+ahead), low(R+ahead)]
        for q in ([L, R, e[1], e[0]], [r[0], r[1], L, e[0]], [r[2], r[3], e[1], R]):
            m.face(q, tex, both=True)

    # ---- motion ----

    def circle(self, m, radius, period, phase=0, bank=12, reverse=False):
        keys = []
        for i in range(17):
            a = i*np.pi/8*(-1 if reverse else 1)
            p = m.place + radius*np.array([np.sin(a), 0, np.cos(a)])
            keys.append((round(period*i/16), p, ((-90 if reverse else 90)+math.degrees(a), 0, -bank if reverse else bank)))
        self.t.motion.keys(m, keys, phase=phase)

    def mover(self, name, at, heading=0.):
        return self.world(at, heading, name=name)

    # ---- done ----

    def finish(self):
        self.guides()
        pads(self.r, 15 if self.t.ship_class == 3 else 12)
        polys = [q for p in self.static.polygons for q in pieces(p)]
        lo = np.array([np.min(p.points, 0) for p in polys])
        hi = np.array([np.max(p.points, 0) for p in polys])

        mid = (lo+hi)/2
        cells = {}
        for i, key in enumerate(map(tuple, (mid // 20000).astype(int))):
            cells.setdefault(key, []).append(i)

        def cut(ids):
            ids = np.asarray(ids)
            size = hi[ids].max(0) - lo[ids].min(0)
            if len(ids) == 1 or (size.max() < 34000 and len(ids) <= 240):
                self.t.model('s%d' % len(self.t.models)).polygons = [polys[i] for i in ids]
                return
            ids = ids[np.argsort(mid[ids, int(size.argmax())], kind='stable')]
            cut(ids[:len(ids)//2])
            cut(ids[len(ids)//2:])
        for ids in cells.values():
            cut(ids)
        return self.t
