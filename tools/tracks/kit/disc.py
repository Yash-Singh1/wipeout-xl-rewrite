"""A road read from the player's own Wipeout XL disc, to be dressed and not moved.

The disc's unused track (folder track04) is a finished loop without textures, pads or a start line. DiscRoad reads its
sections as they are and answers the questions the kit asks of a Road. A place on it is a section's number: 12.5 is
halfway along section 12, and 0 is the back edge of section 0. The file written for it holds only the dress (which
tile and colour each face has); platform/original.c puts it on the disc's own faces.
"""
import os
import re
import struct
from pathlib import Path

import numpy as np

from .layout import FLIP, JUMP, Line, Road, Section, TRACK_BASE
from .mesh import unit

UNUSED = 'WIPEOUT2/TRACK04/TRACK.WAD'


class NoDisc(Exception):
    pass


def _image(path):
    path = Path(path)
    if path.suffix.lower() == '.cue':
        m = re.search(r'FILE\s+"([^"]+)"', path.read_text(errors='replace'))
        if not m:
            raise NoDisc('%s names no image' % path)
        path = path.parent / m.group(1)
    return path


def read_file(disc, name):
    """A file of an ISO 9660 image (.cue, .bin or .iso)."""
    with open(_image(disc), 'rb') as f:
        head = f.read(16)
        size, skip = (2352, 24 if head[15] == 2 else 16) if head[:12] == b'\0' + b'\xff' * 10 + b'\0' else (2048, 0)

        def read(lba, n):
            out = bytearray()
            for i in range((n + 2047) // 2048):
                f.seek((lba + i) * size + skip)
                out += f.read(2048)
            return bytes(out[:n])

        def entry(record):
            return struct.unpack_from('<I', record, 2)[0], struct.unpack_from('<I', record, 10)[0]

        volume = read(16, 2048)
        if volume[1:6] != b'CD001':
            raise NoDisc('%s is not a disc image the builder can read (.cue, .bin or .iso)' % disc)
        at = entry(volume[156:190])
        for part in name.upper().split('/'):
            folder, i, found = read(*at), 0, None
            while i < len(folder):
                n = folder[i]
                if not n:
                    i = (i // 2048 + 1) * 2048
                    continue
                if folder[i + 33:i + 33 + folder[i + 32]].decode('latin1').split(';')[0].upper() == part:
                    found = entry(folder[i:i + n])
                    break
                i += n
            if not found:
                raise NoDisc('%s has no %s' % (disc, name))
            at = found
        return read(*at)


def wad(data):
    count = struct.unpack_from('<H', data)[0]
    at, parts = 2 + count * 25, {}
    for i in range(count):
        name, size = struct.unpack_from('<16sI', data, 2 + i * 25)
        parts[name.split(b'\0')[0].decode('latin1').lower()] = data[at:at + size]
        at += size
    return parts


def unused():
    """The parts of the unused track on the disc WIPEOUT_XL_DISC names."""
    disc = os.environ.get('WIPEOUT_XL_DISC')
    if not disc:
        raise NoDisc('set WIPEOUT_XL_DISC to your Wipeout XL disc image (.cue): this design dresses its unused track')
    return wad(read_file(disc, UNUSED))


def stamp(data):
    """FNV-1a, as original.c's Stamp: tells whether a disc has the road a dress was made for."""
    h = 0x811C9DC5
    for b in data:
        h = (h ^ b) * 0x01000193 & 0xFFFFFFFF
    return h


class Face:
    """One face of the disc's road. points: front right, front left, back left, back right, as the game has them."""

    def __init__(self, index, points, normal):
        self.index, self.points, self.normal = index, points, normal
        self.tile = None
        self.colour = None      # its own light, in place of the section's
        self.flip = False

    @property
    def centre(self):
        return sum(self.points) / 4


class DiscRoad(Road):
    """The disc's sections in their own order, each with two walls a side and most with a roof."""

    def __init__(self, parts, start):
        trv, trf, trs = parts['track.trv'], parts['track.trf'], parts['track.trs']
        self.stamp = b'DRESS04\0' + struct.pack('<II', stamp(trv), stamp(trf))
        world = np.frombuffer(trv, '>i4').reshape(-1, 4)[:, :3] * np.array([1., -1., 1.])
        faces = [struct.unpack_from('>4h3h2B', trf, i) for i in range(0, len(trf), 20)]
        self.lanes, self.corners, self.sections = [], [], []
        self.pits = None
        self.lane_sections = []
        count = len(trs) // 156
        for i in range(count):
            junction, prev, nxt, cx, cy, cz = struct.unpack_from('>6i', trs, i * 156)
            first, n, _, _, flags = struct.unpack_from('>5h', trs, i * 156 + 142)
            if nxt == -1 and i + 1 < count:     # (the jump never joined: original.c's UnusedParts joins it too)
                nxt, flags = i + 1, flags | JUMP
            if prev == -1:
                prev = i - 1
            if junction != -1 or nxt != (i + 1) % count:
                raise ValueError('section %d: a dressed road is one plain loop' % i)
            own = {k: faces[k] for k in range(first, first + n)}
            base = [k for k, f in own.items() if f[8] & TRACK_BASE]
            if len(base) != 2 or n not in (6, 7):
                raise ValueError('section %d: expected two road faces and two walls a side' % i)
            edge = lambda k, a, b: (tuple(world[own[k][a]]), tuple(world[own[k][b]]))
            before = {edge(k, 0, 3): k for k in own}    # the face to the left of each edge
            after = {edge(k, 1, 2): k for k in own}

            def face(k):
                f = own[k]
                return Face(k, [world[v] for v in f[:4]], unit(np.array([f[4], -f[5], f[6]], float)))

            left = [before[edge(base[0], 1, 2)]]
            left.append(before[edge(left[0], 1, 2)])
            right = [after[edge(base[1], 0, 3)]]
            right.append(after[edge(right[0], 0, 3)])
            roof = [k for k in own if k not in base + left + right]
            L, R = face(base[0]), face(base[1])
            up = unit(L.normal + R.normal)
            sec = Section(Line(L.points[2], L.points[3], R.points[3], up), Line(L.points[1], L.points[0], R.points[0], up))
            sec.flags, sec.prev, sec.next = flags, prev, nxt
            sec.road = [L, R]
            sec.walls = {-1: [face(k) for k in left], 1: [face(k) for k in right]}     # from the road up
            sec.roof = face(roof[0]) if roof else None
            sec.game_centre = np.array([cx, cy, cz], float)
            sec.profile = True
            R.flip = True
            for f in sec.walls[1]:
                f.flip = True
            # The cross sections, from the top of the left wall down round the road to the top of the right.
            for line, (l, r) in ((sec.front, (1, 0)), (sec.back, (2, 3))):
                line.ring = [sec.walls[-1][1].points[l], sec.walls[-1][0].points[l], L.points[l], L.points[r],
                             R.points[r], sec.walls[1][0].points[r], sec.walls[1][1].points[r]]
            sec.height = float(np.mean([(sec.front.ring[k] - L.points[0]) @ up for k in (0, 6)]))
            sec.headroom = min(float((line.ring[k] - line.mid) @ up) for line in (sec.back, sec.front) for k in (0, 6))
            self.sections.append(sec)
        self.main, self.start = count, start
        self.gates = None       # the two checkpoints after the start, where thirds of the lap fall badly
        self.numbers = list(range(count))
        # Distance along the lap: over each section, and over the gap after a jump.
        self.begins, at = [], 0.0
        for i, sec in enumerate(self.sections):
            self.begins.append(at)
            sec.length = float(np.linalg.norm(sec.front.mid - sec.back.mid))
            sec.s = at + sec.length / 2
            sec.place = i + .5
            at += sec.length
            if sec.flags & JUMP:
                at += float(np.linalg.norm(self.sections[sec.next].back.mid - sec.front.mid))
        self.length = at
        self.section_length = float(np.median([s.length for s in self.sections]))
        self.ends = np.array(self.begins + [at])

    # ---- places ----

    def s(self, place):
        place = float(place) % self.main
        i = int(place)
        return self.begins[i] + (self.ends[i + 1] - self.begins[i]) * (place - i)

    def place(self, s):
        s %= self.length
        i = min(int(np.searchsorted(self.ends, s, 'right')) - 1, self.main - 1)
        return i + (s - self.begins[i]) / (self.ends[i + 1] - self.ends[i])

    def index(self, place):
        return int(float(place)) % self.main

    def line_at(self, at):
        at %= self.length
        i = min(int(np.searchsorted(self.ends, at, 'right')) - 1, self.main - 1)
        sec = self.sections[i]
        d = at - self.begins[i]
        a, b, f = sec.back, sec.front, d / sec.length
        if f > 1:       # in the air after a jump
            a, b = sec.front, self.sections[sec.next].back
            f = (d - sec.length) / (self.ends[i + 1] - self.begins[i] - sec.length)
        mix = lambda p, q: p + (q - p) * f
        return Line(mix(a.left, b.left), mix(a.mid, b.mid), mix(a.right, b.right), unit(mix(a.up, b.up)))

    def turn(self, i, ahead=3):
        """How far the road turns over the next sections, in radians: positive to the right."""
        a, b = self.sections[i % self.main].heading, self.sections[(i + ahead) % self.main].heading
        t = np.arctan2(b[0], b[2]) - np.arctan2(a[0], a[2])
        return float((t + np.pi) % (2 * np.pi) - np.pi)

    # ---- the dress ----

    def files(self, library, light, gates, radius):
        """What stands in for trv, trf, trs and vew, and track.tex."""
        names = {t.name: i for i, t in enumerate(library)}
        if len(names) > 24:
            raise ValueError('%d tiles: the game has room for 24' % len(names))
        dress, radii, tex, used = b'', b'', b'', set()
        for i, sec in enumerate(self.sections):
            for side in (0, 1):
                sec.road[side].tile = sec.tiles[side]
            # In the order XL's own tunnels have them: its collisions look for the left walls before the road.
            order = [*reversed(sec.walls[-1]), *sec.road, *sec.walls[1]] + ([sec.roof] if sec.roof else [])
            for k, f in enumerate(order):
                if f.tile not in names:
                    raise ValueError('section %d: no tile named %s' % (i, f.tile))
                used.add(f.tile)
                flags = FLIP if f.flip else 0
                if k in (2, 3):
                    flags |= TRACK_BASE | sec.marks[k - 2] | (0x80 if i in gates else 0)
                colour = f.colour
                if colour is None:
                    colour = light.at(f.centre, f.normal) * sec.light * (1 if sec.tint is None else np.asarray(sec.tint))
                c = [int(v) for v in np.clip(np.round(np.broadcast_to(colour, 3) * 128), 0, 255)]
                dress += struct.pack('<H5Bx', f.index, names[f.tile], flags, *c)
                tex += bytes([names[f.tile], flags])
            radii += struct.pack('<h', radius(sec.game_centre, sec))
        return self.stamp, dress, radii, b'', tex, None, sorted(set(names) - used)
