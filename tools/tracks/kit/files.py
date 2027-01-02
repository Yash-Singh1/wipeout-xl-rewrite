"""Writes a track as the game's files: the road (track.trv, .trf, .trs, .vew), its tiles, the scenery, the sky, their
textures with places in video memory, how the scenery moves, and the menu's model; all in one packed file that
platform/newtracks.c reads (assets/tracks/*.trk)."""
import math
import struct
import zlib

import numpy as np

from . import layout, mesh
from .paint import quantize, shrink

VIEW_LEVELS = 3


# ---- video memory: the second half, which only guests' tracks use (platform/original.c, Layout) ----

class Memory:
    """Places for pictures, 64 x 256 pages (the columns 3-5 left out: the Saturn version's), palettes at the bottom
    right."""

    def __init__(self):
        self.pages = [[] for _ in range(28)]
        self.shelves = {}
        self.small = self.large = 0
        self.palettes = {}

    def image(self, w, h):
        for page in range(28):
            if 3 <= page % 16 <= 5:
                continue
            shelves = self.shelves.setdefault(page, [])
            for s in shelves:       # (x used, y, height)
                if s[2] == h and s[0] + w <= 64:
                    x = s[0]
                    s[0] += w
                    return page % 16 * 64 + x, 512 + page // 16 * 256 + s[1]
            y = sum(s[2] for s in shelves)
            if y + h <= 256:
                shelves.append([w, y, h])
                return page % 16 * 64, 512 + page // 16 * 256 + y
        raise ValueError('video memory is full')

    def palette(self, colours, own=False):
        key = tuple(colours)
        if not own and key in self.palettes:
            return self.palettes[key]
        if len(colours) == 16:
            at = 768 + self.small % 16 * 16, 768 + self.small // 16
            self.small += 1
        else:
            at = 768, 1023 - self.large
            self.large += 1
        if 768 + (self.small + 15) // 16 > 1023 - self.large + 1:
            raise ValueError('the palettes are too many')
        if not own:
            self.palettes[key] = at
        return at

    def used(self):
        return sum(sum(s[2] for s in v) for v in self.shelves.values()) / (22 * 256)


def tim(pixels, colours, place, palette_place):
    h, w = pixels.shape
    if len(colours) == 16:
        data = (pixels[:, 0::2] | pixels[:, 1::2] << 4).astype(np.uint8)
        words = w // 4
    else:
        data = pixels.astype(np.uint8)
        words = w // 2
    out = struct.pack('<II', 0x10, 8 | (0 if len(colours) == 16 else 1))
    out += struct.pack('<IHHHH', 12 + len(colours) * 2, *palette_place, len(colours), 1)
    out += np.asarray(colours, '<u2').tobytes()
    out += struct.pack('<IHHHH', 12 + words * 2 * h, *place, words, h)
    return out + data.tobytes()


def tiles(library, memory):
    """library.cmp's pictures and library.ttf: of each tile 16 pieces near (each with 16 colours of its own), 4 at the
    middle distance and 1 far."""
    tims, template = [], []
    for t in library:
        for k, across in ((1, 4), (2, 2), (4, 1)):
            picture = t.picture if k == 1 else shrink(t.picture, k)
            solid = np.ones((128, 128), bool)
            if t.alpha is not None:
                cover = t.alpha.reshape(128 // k, k, 128 // k, k).mean((1, 3))
                picture = shrink(t.picture * t.alpha[:, :, None], k) / np.maximum(cover, 1e-6)[:, :, None]
                solid = cover >= .5
            size = 128 // k
            x, y = memory.image(size // 4, size)
            for n in range(across * across):
                c, r = n % across, n // across
                piece = picture[r * 32:r * 32 + 32, c * 32:c * 32 + 32]
                # each piece's colours are its own, but its neighbours' edges are seen when they are chosen
                r0, c0 = max(0, r * 32 - 3), max(0, c * 32 - 3)
                around = picture[r0:r * 32 + 35, c0:c * 32 + 35]
                from .paint import kmeans
                seen = solid[r * 32:r * 32 + 32, c * 32:c * 32 + 32]
                if seen.all():
                    palette = kmeans(around, 16)
                    pixels, colours = quantize(piece, seen, 'solid', 16, .5, palette)
                elif seen.any():
                    pixels, colours = quantize(piece, seen, 'cut', 16, .5, kmeans(piece[seen], 15))
                else:
                    pixels, colours = np.zeros((32, 32), int), np.zeros(16, int)
                template.append(len(tims))
                tims.append(tim(pixels, colours, (x + c * 8, y + r * 32), memory.palette(colours)))
    return tims, struct.pack('>%dh' % len(template), *template)


def pictures(textures, memory):
    out = []
    for t in sorted(range(len(textures)), key=lambda i: (-textures[i].h, -textures[i].w)):
        x = textures[t]
        x.place = memory.image(x.w // (4 if x.colours == 16 else 2), x.h)
    for x in textures:
        x.palette_place = memory.palette(x.palette, x.own)
        out.append(tim(x.pixels, x.palette, x.place, x.palette_place))
    return out


def sequence(tims):
    """As the container keeps a texture sequence: a count, the sizes, the pictures (packed by the game's side)."""
    return struct.pack('<I', len(tims)) + b''.join(struct.pack('<I', len(t)) for t in tims) + b''.join(tims)


# ---- the road ----

class Faces:
    def __init__(self):
        self.vertices, self.index, self.faces = [], {}, []

    def vertex(self, p):
        q = int(round(p[0])), -int(round(p[1])), int(round(p[2]))
        if q not in self.index:
            self.index[q] = len(self.vertices)
            self.vertices.append(q)
        return self.index[q]

    def add(self, points, inward, tile, flags, colour):
        p = [np.asarray(q, float) for q in points]
        n = np.cross(p[1] - p[0], p[2] - p[0]) + np.cross(p[2] - p[0], p[3] - p[0])
        n = mesh.unit(n)
        if np.dot(n, inward) < 0:
            n = -n
        normal = [int(round(n[0] * 4096)), -int(round(n[1] * 4096)), int(round(n[2] * 4096))]
        c = [int(v) for v in np.clip(np.round(np.asarray(colour) * 128), 0, 255)]
        self.faces.append(([self.vertex(q) for q in p], normal, tile, flags, c))


def road_files(road, library, light, gates, radius_objects):
    """trv, trf, trs, vew, and track.tex."""
    names = {t.name: i for i, t in enumerate(library)}
    if len(names) > 24:
        raise ValueError('%d tiles: the game has room for 24' % len(names))
    f, records, tex = Faces(), [], b''
    used = set()

    def number(tile):
        if tile not in names:
            raise ValueError('no tile named %s' % tile)
        used.add(tile)
        return names[tile]

    for i, sec in enumerate(road.sections):
        first = len(f.faces)
        b, a = sec.back, sec.front          # (front: towards the next section)
        prof = sec.profile
        up = (a.up + b.up) / 2
        lit = lambda pts, n: light.at(sum(pts) / len(pts), n) * sec.light * (1 if sec.tint is None else np.asarray(sec.tint))
        left = []
        for k in range(len(prof.points) - 1):
            (o0, u0), (o1, u1) = prof.points[k], prof.points[k + 1]
            pts = [a.wall(-1, o0, u0), a.wall(-1, o1, u1), b.wall(-1, o1, u1), b.wall(-1, o0, u0)]
            left.append((pts, prof.tiles[k]))
        right = []
        for k in range(len(prof.right_points) - 1):
            (o0, u0), (o1, u1) = prof.right_points[k], prof.right_points[k + 1]
            pts = [a.wall(1, o1, u1), a.wall(1, o0, u0), b.wall(1, o0, u0), b.wall(1, o1, u1)]
            right.append((pts, prof.right[k]))

        def wall(pts, tile, flags):
            mid = sum(pts) / 4
            inward = sec.centre + up * 600 - mid
            n = mesh.unit(np.cross(pts[1] - pts[0], pts[2] - pts[0]))
            n = n if np.dot(n, inward) > 0 else -n
            f.add(pts, inward, number(tile), flags, lit(pts, n))
        if not sec.left_open:
            for pts, tile in reversed(left):
                wall(pts, tile, 0)
        for side in (0, 1):
            e = lambda line: line.left if side == 0 else line.right
            pts = [a.mid, a.left, b.left, b.mid] if side == 0 else [a.right, a.mid, b.mid, b.right]
            f.add(pts, up, number(sec.tiles[side]), 1 | (4 if side else 0) | sec.marks[side] | (0x80 if i in gates else 0),
                  lit(pts, up))
        if not getattr(sec, 'right_open', False):
            for pts, tile in right:
                wall(pts, tile, 4)
        if prof.roof:
            (o, u), (o1, u1) = prof.points[-1], prof.right_points[-1]
            pts = [a.wall(-1, o, u), a.wall(1, o1, u1), b.wall(1, o1, u1), b.wall(-1, o, u)]
            f.add(pts, -up, number(prof.tiles[-1]), 0, lit(pts, -up))
        faces = f.faces[first:]
        if len(faces) > 7:
            raise ValueError('section %d has %d faces: 7 at most' % (i, len(faces)))
        centre = np.mean([np.array(f.vertices[v], float) for face in faces for v in face[0]], 0)
        records.append((first, len(faces), centre))
        for face in faces:
            tex += bytes([face[2], face[3]])
    trv = b''.join(struct.pack('>4i', *v, 0) for v in f.vertices)
    trf = b''.join(struct.pack('>4h3h2B3Bx', *v, *n, t, fl, *c) for v, n, t, fl, c in f.faces)
    if len(f.vertices) > 32000 or len(f.faces) > 32000:
        raise ValueError('too many faces')

    # the view lists, the nearest first, along both ways where the road splits
    S = road.sections
    count = len(S)

    def walk(i, step, n):
        out, at = [], [i]
        for _ in range(n):
            nxt = []
            for j in at:
                k = S[j].next if step > 0 else S[j].prev
                nxt.append(k)
                q = S[j].junction
                if q >= 0 and ((step > 0 and S[q].flags & layout.JUNCTION_START) or
                               (step < 0 and S[q].flags & layout.JUNCTION_END)) and S[q].next != j:
                    nxt.append(q)
            at = list(dict.fromkeys(nxt))
            out.append(at)
        return out

    def runs(ids, most):
        ids = sorted(set(ids))[:]
        out = []
        for i in ids:
            if out and out[-1][0] + out[-1][1] == i:
                out[-1][1] += 1
            else:
                out.append([i, 1])
        return out[:most]

    vew, counts = b'', []
    for i in range(count):
        ahead, behind = walk(i, 1, 42), walk(i, -1, 10)
        order = [i, ahead[0][0], ahead[1][0], behind[0][0]]
        near = list(dict.fromkeys(order))
        rest = [k for g in (behind[1:3] + ahead[2:5] + [ahead[0][1:], ahead[1][1:]]) for k in g if k not in near]
        middle = list(dict.fromkeys(rest))[:7]
        far = [k for g in ahead + behind for k in g if k not in near and k not in middle]
        here = []
        for ids in (near, middle, far):
            r = runs(ids, 6)
            flat = [v for run in r for v in run]
            for _ in range(5):
                vew += struct.pack('>%dh' % len(flat), *flat)
            here.append(len(flat))
        counts.append(here)

    trs = b''
    for i, sec in enumerate(S):
        first, n, centre = records[i]
        r = bytearray(156)
        struct.pack_into('>6i2h', r, 0, sec.junction, sec.prev, sec.next, *[int(round(v)) for v in centre], 8, 0)
        for d in range(5):
            struct.pack_into('>3h', r, 96 + d * 6, *counts[i])
        # the sections whose edges are drawn whole towards more finely cut neighbours
        a, b = walk(i, 1, 7), walk(i, -1, 8)
        struct.pack_into('>4h', r, 126, a[2][0], b[3][0], 0, 0)
        struct.pack_into('>4h', r, 134, a[6][0], b[7][0], 0, 0)
        struct.pack_into('>6hbB', r, 142, first, n, radius_objects(centre, sec), 32767, sec.flags, i, 0, 0)
        trs += r
    return trv, trf, trs, vew, tex, records, sorted(set(names) - used)


# ---- how the scenery moves ----

class Motion:
    """What moves. Frames are the game's (30 a second)."""

    def __init__(self):
        self.items = []

    def spin(self, model, axis, frames, start=0.0):
        """Turns about its own middle (its pivot): a turn every `frames` (negative: the other way)."""
        if not frames:
            raise ValueError('spin needs a nonzero period')
        self.items.append(dict(kind=1, name=model.name, a='xyz'.index(axis), b=frames, c=int(start * 4096), keys=[]))

    def keys(self, model, keys, smooth=True, trigger=None, loop=True, phase=0, *, lap=0, wait=False, earlier=False, radius=0,
             both_routes=False):
        """Goes through keys, each (frame, (x, h, z)) or (frame, (x, h, z), (heading, pitch, roll) in degrees) or with a
        fourth, False: not seen from there on. trigger: a place of the road: it goes once each time the player passes
        it. both_routes also accepts the matching section of a parallel lane. With lap set it only fires once, on that lap. wait shows the first pose until then, earlier also on
        previous laps. radius uses distance to the first key instead of a road section (including from the pits)."""
        if both_routes and (trigger is None or radius or phase):
            raise ValueError('both_routes needs a section trigger and no radius or phase')
        if not 0 <= lap <= 255 or radius < 0:
            raise ValueError('invalid lap or trigger radius')
        if (wait or radius) and not lap:
            raise ValueError('waiting and proximity require a lap')
        if earlier and not wait:
            raise ValueError('earlier needs a waiting pose')
        if lap and (bool(radius) == (trigger is not None) or phase):
            raise ValueError('a lap event needs either a section or a radius and no phase')
        # MOVE_KEYS in portnew.c: retain the existing record size. A radius
        # trigger uses the phase slot and needs no particular section.
        flags = int(loop) | int(wait) << 1 | int(earlier) << 2 | int(bool(radius)) << 3 | lap << 8
        out = []
        for k in keys:
            at = k[1]
            turn = k[2] if len(k) > 2 and k[2] is not None else (0, 0, 0)
            seen = k[3] if len(k) > 3 else True
            out.append((int(k[0]), int(round(at[0])), -int(round(at[1])), int(round(at[2])),
                        *[int(round(t / 360 * 4096)) for t in turn], int(bool(seen))))
        if len(out) < 2 or any(a[0] >= b[0] for a, b in zip(out, out[1:])):
            raise ValueError('%s needs at least two keys with increasing frames' % model.name)
        self.items.append(dict(kind=2, name=model.name, a=1 if smooth else 0, b=radius or phase, c=flags, keys=out,
                               trigger=trigger, both_routes=both_routes))

    def blink(self, model, on, off, phase=0):
        """Seen for `on` frames, then not for `off`."""
        if on <= 0 or off <= 0 or on + off > 2147483647:
            raise ValueError('blink needs positive on and off durations')
        self.items.append(dict(kind=3, name=model.name, a=on, b=off, c=phase, keys=[]))

    def cycle(self, texture, first, last, frames, where='scene'):
        """A texture's colours first..last (of its palette) go round one step every `frames` (its texture is made with
        own=True)."""
        if frames <= 0 or not 0 <= first <= last < 16:
            raise ValueError('cycle needs a positive frame count and palette indices 0..15 in order')
        self.items.append(dict(kind=4, name='', a=texture, b=frames, c=first | last << 8, keys=[]))

    def flash(self, texture, frames, pattern, dark=.15):
        """A texture's light goes on and off: pattern a string of 1 (on), - (half) and 0, a step every `frames` (its
        texture is made with own=True)."""
        if frames <= 0 or not pattern or set(pattern) - set('01-'):
            raise ValueError('flash needs a positive frame count and a nonempty pattern of 0, 1 and -')
        self.items.append(dict(kind=5, name='', a=texture, b=frames, c=int(dark * 256), pattern=pattern, keys=[]))

    def bytes(self, road):
        if len(self.items) > 128:  # MAX_MOVERS in portnew.c
            raise ValueError('too many moving objects or palettes')
        out = struct.pack('<I', len(self.items))
        for m in self.items:
            keys = m['keys']
            a, b, c = m['a'], m['b'], m['c']
            trigger = -1 if m.get('trigger') is None else road.numbers[road.index(m['trigger'])]
            if m.get('both_routes'):
                # _lane assigns each auxiliary section its main road place.
                here = road.numbered(trigger).place
                others = [n for n, sec in zip(road.numbers, road.sections) if sec.flags & layout.BRANCH and sec.place == here]
                if len(others) != 1:
                    raise ValueError('%s needs a trigger inside one fork or pit lane' % m['name'])
                b, c = others[0], c | 16
            palette = b''
            if m['kind'] == 6:
                # Each key is a packed 4-bit image. The trailer locates its shared VRAM slot.
                if not hasattr(a, 'place'):
                    raise ValueError('unused flipbook: ' + a.name)
                clut = a.palette_place[0] | a.palette_place[1] << 16
                out += struct.pack('<16siiiiii', b'', 6, clut, b, c, -1, len(keys))
                out += b''.join(keys) + struct.pack('<HH28x', *a.place)
                continue
            if m['kind'] in (4, 5):
                t = a
                a = t.palette_place[0] | t.palette_place[1] << 16
                palette = np.asarray(t.palette, '<u2').tobytes()
                if len(t.palette) != 16 or not t.own:
                    raise ValueError('%s: a texture that moves has 16 colours of its own (own=True)' % t.name)
            if m['kind'] == 5:
                p = ['0-1'.index(x) for x in m['pattern']]
                keys = [(v, 0, 0, 0, 0, 0, 0, 0) for v in p]
            out += struct.pack('<16siiiiii', m['name'].encode()[:15], m['kind'], a, b, c, trigger, len(keys))
            for k in keys:
                out += struct.pack('<8i', *k)
            out += palette.ljust(32, b'\0')
        return out


# ---- the whole ----

def menu_model(road, colours, name, landmarks=None):
    """Build a small solid viaduct with a separate deck for each branch.
    Reserve roughly half the vertex budget for the course's landmarks."""
    pts = np.array([s.centre for s in road.sections])
    mid = (pts.min(0) + pts.max(0)) / 2
    scale = 444 / np.abs(pts - mid)[:, [0, 2]].max()
    m = mesh.Model(name, mesh.Light(), pivot=(0, 0, 0))
    side, low, high, start = np.array(colours, float)
    step = max(1, math.ceil(len(pts)/114))
    depth = np.array([0, 18, 0])

    def project(p):
        return (p - mid) * scale * [1, 1.45, 1]

    def edge(line, width):
        centre = project(line.mid)
        t = (line.mid[1]-pts[:,1].min()) / max(1, np.ptp(pts[:,1]))
        return centre-width*line.out, centre+width*line.out, low*(1-t)*.65 + high*(.52+.48*t)

    def deck(sections, width, main):
        i = 0
        while i < len(sections):
            j = min(i+step, len(sections))
            for k in range(i,j):
                if sections[k].flags & layout.JUMP:
                    j = k+1
                    break
            a,b,ca = edge(sections[i].back, width)
            d,c,cb = edge(sections[j-1].front, width)
            if main and i <= road.start < j:
                ca = cb = start
            m.face([a,b,c,d], colour=[ca,ca,cb,cb], both=True, lit=False)
            for x,y in ((a,d),(c,b)):
                m.face([x,y,y-depth,x-depth], colour=[side*1.3,side*1.3,side*.42,side*.42], both=True, lit=False)
            m.face([a-depth,b-depth,c-depth,d-depth],colour=side*.5,both=True,lit=False)
            i = j

    deck(road.sections[:road.main], 17, True)
    for lane in road.lanes:
        deck(lane['sections'], 10, False)
    for i in range(0,road.main,max(1,road.main//11)):
        m.move(project(road.sections[i].back.mid))
        m.box(-10,10,-68,-9,-10,10,colour=side*1.5,taper=.8)
    if landmarks:
        landmarks(m,road,project)
    return m


def opening_view(track):
    """XLT1's spare word. Zero keeps the opening view above the starting grid."""
    if track.opening_view is None:
        return 0
    section, heading, height = track.opening_view
    if not isinstance(section, int) or not 0 <= section < min(65535, len(track.road.sections)):
        raise ValueError('opening view needs a valid section index')
    if not math.isfinite(heading) or not 100 <= height <= 25500:
        raise ValueError('opening view needs a heading and height from 100 to 25500')
    return section + 1 | (round(heading * 256 / 360) % 256) << 16 | round(height / 100) << 24


def validate(track):
    """Reject mistakes before truncating strings or exceeding game arrays."""
    road = track.road
    for field, value, limit in [('title', track.name, 31), ('model id', track.model_name, 15), ('text', track.text, 47)]:
        if not value.isascii() or not value.isprintable() or len(value) > limit or (field != 'text' and not value.strip()):
            raise ValueError('%s must fit %d printable ASCII characters' % (field, limit))
    if track.ship_class not in range(4) or track.weather not in range(3):
        raise ValueError('ship class must be 0..3 and weather 0..2')
    if len(track.seconds) != 3 or not all(isinstance(v, int) and v > 0 for v in track.seconds):
        raise ValueError('supply three positive whole checkpoint times in seconds')
    if len(set(t.name for t in track.tiles)) != len(track.tiles):
        raise ValueError('duplicate tile name')
    if not road.sections:
        raise ValueError('call road.build() before writing the track')
    if sum(lane['red'] for lane in road.lanes) > 1:
        raise ValueError('the game has one pit entrance per course')
    weapons = 0
    for i, sec in enumerate(road.sections):
        if sec.profile is None:
            raise ValueError('missing wall profile on section %d at %.2f' % (i, sec.place))
        weapons += sum(bool(m & (layout.WEAPON_LEFT | layout.WEAPON_RIGHT)) for m in sec.marks)
    if weapons > 64:
        raise ValueError('%d weapon pads, maximum 64' % weapons)


def write(path, track):
    """track: a kit.Track. Writes its file and returns a report."""
    validate(track)
    road, light = track.road, track.light
    report, issues = road.report()
    memory = Memory()
    library, ttf = tiles(track.tiles, memory)
    scene_textures = [t for t in track.textures]
    sky_textures = list(track.sky_textures)
    # only those used
    use = {id(p.texture) for m in track.models for p in m.polygons if p.texture}
    scene_textures = [t for t in scene_textures if id(t) in use]
    known = {id(t) for t in scene_textures}
    lost = {p.texture.name for m in track.models for p in m.polygons if p.texture and id(p.texture) not in known}
    if lost:
        raise ValueError('textures not in the track: %s' % ', '.join(sorted(lost)))
    names = [m.name for m in track.models if m.polygons]
    moved = {m['name'] for m in track.motion.items if m['name']}
    for n in moved:
        if names.count(n) != 1:
            raise ValueError('the moving model %s is there %d times' % (n, names.count(n)))
    scene_tims = pictures(scene_textures, memory)
    sky_tims = pictures(sky_textures, memory)
    models = [m for m in track.models if m.polygons]
    widen = {}
    scene, made = mesh.write(models, scene_textures)
    sky, sky_made = mesh.write(track.sky, sky_textures)

    # (a moving model is looked for from its whole path: its reach is made as long)
    for item in track.motion.items:
        for m in models:
            if item['kind'] == 2 and m.name == item['name']:
                m.extent += max(np.linalg.norm(np.array([k[1], -k[2], k[3]]) - m.middle) for k in item['keys'])
                widen[m.name] = int(min(m.extent, 1000000))
    scene = bytearray(scene)
    at = 0
    for m in models:        # (made in this order; the reach is at 52 of each)
        at = scene.index(m.name.encode().ljust(16, b'\0'), at)
        if m.name in widen:
            struct.pack_into('>i', scene, at + 52, widen[m.name])
        at += 144
    middles = np.array([m.middle for m in models]) if models else np.zeros((0, 3))
    crowd = [0]

    def radius(centre, sec):
        """How far the game looks for a section's scenery: no further than its list of 128 has room for (the far view
        draws what is beyond)."""
        # Both centres are already in game coordinates (positive Y down).
        # Bound by the global box alone. The integer distance and local
        # visibility tests in radscn.c can only discard entries from it.
        distance = np.abs(middles - np.rint(centre)).max(1)
        for r in range(32000, 3000, -1000):
            n = int((distance < r * (2 if sec.flags & layout.JUMP else 1)).sum())
            if n <= 110:
                crowd[0] = max(crowd[0], n)
                return r
        raise ValueError('too much scenery about (%d, %d)' % (centre[0], centre[2]))

    third = road.main / 3
    gates = [road.start, int(road.start + third) % road.main, int(road.start + 2 * third) % road.main]
    gates[1:] = getattr(road, 'gates', None) or gates[1:]
    # (a gate is not put in a jump, on a pad or where the road splits)
    for g in (1, 2):
        for _ in range(road.main):
            i = gates[g]
            sec = road.sections[i]
            if (i not in gates[:g] and not sec.flags and sec.junction < 0 and not any(sec.marks)
                    and not road.sections[(i - 1) % road.main].flags):
                break
            gates[g] = (i + 1) % road.main
        else:
            raise ValueError('no free road section for checkpoint %d' % (g + 1))
    dressed = hasattr(road, 'files')
    trv, trf, trs, vew, tex, records, unused = (road.files(track.tiles, light, gates, radius) if dressed else
                                                road_files(road, track.tiles, light, gates, radius))
    check = b''.join(struct.pack('<hi', road.numbers[gates[i]], track.seconds[i]) if i < 3 else struct.pack('<hi', -1, 0) for i in range(6))
    pit = (0, 0)
    if road.pits:
        pit = road.numbers[road.pits[0]], road.numbers[road.pits[0] + 1]     # the two sections it leaves the road from
    menu, _ = mesh.write([menu_model(road, track.menu_colours, track.model_name, track.menu_landmarks)], [])
    info = struct.pack('<32s16s7iI48s', track.name.encode(), track.model_name.encode(), track.ship_class, road.numbers[road.start], -track.sky_height,
                       pit[0], pit[1], track.weather, track.order, opening_view(track), track.text.upper().encode())
    parts = [info, trv, trf, trs, vew, sequence(library), ttf, sequence(scene_tims), sequence(sky_tims), scene, sky, tex, check,
             track.motion.bytes(road), menu]
    body = struct.pack('<%dI' % len(parts), *[len(p) for p in parts]) + b''.join(p + bytes(-len(p) % 4) for p in parts)
    packed = zlib.compress(body, 9)
    if len(body) > 32 * 1024**2 or len(packed) + 12 > 16 * 1024**2:
        raise ValueError('XLT1 exceeds the port limit of 16 MiB packed or 32 MiB unpacked')
    with open(path, 'wb') as out:
        out.write((b'XLD1' if dressed else b'XLT1') + struct.pack('<II', len(body), len(packed)) + packed)
    polygons = sum(r[2] for r in made)
    lines = [report,
             'scenery: %d models, %d polygons (largest %s with %d), at most %d near; sky %d polygons' % (
                 len(made), polygons, *max(((r[0], r[2]) for r in made), key=lambda r: r[1], default=('-', 0)), crowd[0],
                 sum(r[2] for r in sky_made)),
             'textures: %d tiles, %d scenery, %d sky; %.0f%% of the video memory; file %d KB' % (
                 len(track.tiles), len(scene_textures), len(sky_textures), memory.used() * 100, len(packed) // 1024)]
    if unused:
        lines.append('tiles not used: ' + ', '.join(unused))
    for x in issues:
        lines.append('! ' + x)
    return '\n'.join(lines)
