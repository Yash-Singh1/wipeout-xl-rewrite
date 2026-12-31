"""The road of a track: a plan of corners turned into XL's sections, faces and view lists.

A plan is a closed list of corners, Corner(x, z, h, r): where two straights would meet, how high the road is there and
the radius it is turned with. Everything along the road is placed by its *place*: 3.0 is the middle of corner 3, 3.5 is
halfway along the road from there to the middle of corner 4. Units are the game's (the road is 3500 across, a section
about 1780 long, a ship about 450). Heights go up; the game's y goes down, and is only met in the files written.

A corner may have a name; a place is then also 'name', 'name+5000' or 'name-1200' (units along the road from it), which
stays right when corners are added before it.
"""
import math
import re
from collections import namedtuple

import numpy as np

SECTION = 1780.0
STEP = 100.0            # of the finely sampled line
TRACK_BASE, WEAPON_LEFT, FLIP, WEAPON_RIGHT, SPEED_UP, PIT_LANE = 0x01, 0x02, 0x04, 0x08, 0x20, 0x40
JUMP, JUNCTION_END, BRANCH, JUNCTION_START = 0x01, 0x08, 0x20, 0x10

Corner = namedtuple('Corner', 'x z h r name', defaults=('',))


def smooth(values, sigma):
    """A closed curve smoothed along itself (sigma in units)."""
    n = len(values)
    k = np.fft.fftfreq(n, d=STEP)
    g = np.exp(-2 * (math.pi * k * sigma) ** 2)
    return np.real(np.fft.ifft(np.fft.fft(values, axis=0) * (g[:, None] if values.ndim > 1 else g), axis=0))


def circle(x, z, radius, first, last, h0, h1, name='', step=45):
    """The corners of a part of a circle about (x, z), driven from the compass direction `first` (degrees from its middle,
    0 = +z, 90 = +x) to `last`: clockwise, turning right, when last > first. Its height goes from h0 to h1. Its corners are
    named name0, name1 ..."""
    n = max(2, int(round(abs(last - first) / step)))
    half = math.radians(abs(last - first) / n / 2)
    out = []
    for i in range(n):
        f = (i + 0.5) / n
        a = math.radians(first + (last - first) * f)
        away = radius / math.cos(half)
        out.append(Corner(x + math.sin(a) * away, z + math.cos(a) * away, h0 + (h1 - h0) * f, radius,
                          '%s%d' % (name, i) if name else ''))
    return out


def corners(*rows):
    """A plan in thousands of units: rows (x, z, h, r, name), and lists of corners (helix) among them."""
    out = []
    for row in rows:
        out += row if isinstance(row, list) else [Corner(*[v * 1000 for v in row[:4]], *row[4:])]
    return out


def helix(x, z, radius, first, last, h0, h1, name='', step=45):
    """circle() in thousands of units, for corners()."""
    return circle(x * 1000, z * 1000, radius * 1000, first, last, h0 * 1000, h1 * 1000, name, step)


def ease(t):
    t = np.clip(t, 0, 1)
    return t * t * (3 - 2 * t)


class Profile:
    """The walls beside the road: for each side, points (out, up) from the road's edge outwards, and whether a roof joins
    the two last ones. `tiles` name each wall face's texture from the road outwards, then the roof's; `right` the right side's
    where they are others, and `right_points` its shape."""

    def __init__(self, points, tiles, roof=False, right=None, right_points=None):
        self.points, self.tiles, self.roof = points, tiles, roof
        self.right, self.right_points = right or tiles, right_points or points


class Line:
    """One line across the road, between two sections: its left edge, middle and right edge, and which way is out/up."""

    def __init__(self, left, mid, right, up):
        self.left, self.mid, self.right, self.up = left, mid, right, up
        across = right - left
        self.out = across / np.linalg.norm(across)
        self.wall_scale = {}  # optional (out, height) factors per side at a divider

    def wall(self, side, out, up):
        width, height = self.wall_scale.get(side, (1, 1))
        return self.at(side, out*width, up*height)

    def at(self, side, out, up):
        edge = self.right if side > 0 else self.left
        return edge + self.out * side * out + self.up * up


class Section:
    def __init__(self, back, front):
        self.back, self.front = back, front
        self.flags = 0
        self.junction = -1
        self.prev = self.next = 0
        self.profile = None
        self.left_open = False      # no wall on the left (where a branch leaves or joins)
        self.tiles = ['road', 'road']
        self.marks = [0, 0]         # face flags of the two road faces
        self.place = 0.0
        self.tint = None            # a light of its own: (r, g, b) multiplied in, 1 = as it is
        self.light = 1.0

    @property
    def centre(self):
        return (self.back.mid + self.front.mid) / 2

    @property
    def heading(self):
        d = self.front.mid - self.back.mid
        return d / np.linalg.norm(d)


class Road:
    def __init__(self, corners, width=3500, smoothing=1300, rise=2200, bank=1.0, max_bank=14):
        self.corners = [Corner(*c) for c in corners]
        self.width_at, self.height_at, self.jumps, self.bank_at = [(0.0, width)], [], [], []
        self.smoothing, self.rise, self.bank, self.max_bank = smoothing, rise, bank, max_bank
        self.lanes = []
        self.sections = []
        self._plan()

    # ---- the plan ----

    def _plan(self):
        cs, n = self.corners, len(self.corners)
        points, marks = [], []
        for i, c in enumerate(cs):
            p, a, b = np.array([c.x, c.z], float), cs[i - 1], cs[(i + 1) % n]
            u = np.array([a.x, a.z]) - p
            v = np.array([b.x, b.z]) - p
            lu, lv = np.linalg.norm(u), np.linalg.norm(v)
            u, v = u / lu, v / lv
            turn = math.pi - math.acos(np.clip(np.dot(u, v), -1, 1))
            if turn < 1e-3 or not c.r:
                marks.append(len(points))
                points.append(p)
                continue
            cut = c.r * math.tan(turn / 2)
            if cut > min(lu, lv) * 0.98:
                raise ValueError('corner %d: its radius %d takes %d of a straight of %d' % (i, c.r, cut, min(lu, lv)))
            start, side = p + u * cut, np.sign(u[1] * v[0] - u[0] * v[1])
            normal = np.array([-u[1], u[0]]) * side
            if np.dot(normal, v) < 0:
                normal = -normal
            centre = start + normal * c.r
            steps = max(2, int(c.r * turn / STEP))
            first = start - centre
            sweep = 1 if first[0] * (-u)[1] - first[1] * (-u)[0] > 0 else -1
            marks.append(len(points) + steps // 2)
            for k in range(steps + 1):
                t = sweep * turn * k / steps
                points.append(centre + np.array([first[0] * math.cos(t) - first[1] * math.sin(t),
                                                 first[0] * math.sin(t) + first[1] * math.cos(t)]))
        points = np.array(points)
        gaps = np.linalg.norm(np.roll(points, -1, 0) - points, axis=1)
        s = np.concatenate([[0], np.cumsum(gaps)])
        self.length = s[-1]
        count = int(round(self.length / STEP))
        self.scale = self.length / count
        t = np.arange(count) * self.scale
        closed = np.vstack([points, points[:1]])
        line = np.stack([np.interp(t, s, closed[:, k]) for k in range(2)], 1)
        self.line = smooth(line, self.smoothing)
        self.marks = [s[m] for m in marks]
        self.count = count

    def s(self, place):
        """How far along the road a place is."""
        if isinstance(place, str):
            m = re.match(r'(.+?)([+-]\d+)?$', place)
            named = [i for i, c in enumerate(self.corners) if c.name == m.group(1)]
            if len(named) != 1:
                raise ValueError('%d corners are named %s' % (len(named), m.group(1)))
            return (self.marks[named[0]] + float(m.group(2) or 0)) % self.length
        n = len(self.marks)
        i = int(math.floor(place)) % n
        f = place - math.floor(place)
        a, b = self.marks[i], self.marks[(i + 1) % n]
        if b <= a:
            b += self.length
        return (a + (b - a) * f) % self.length

    def place(self, s):
        s %= self.length
        n = len(self.marks)
        for i in range(n):
            a, b = self.marks[i], self.marks[(i + 1) % n]
            if b <= a:
                b += self.length
            for q in (s, s + self.length):
                if a <= q < b:
                    return i + (q - a) / (b - a)
        return 0.0

    def width(self, place, width):
        self.width_at.append((place, width))

    def height(self, place, h):
        self.height_at.append((place, h))

    def banked(self, place, degrees):
        """The road's own bank at a place (positive: the right edge down), in place of the one its turning gives."""
        self.bank_at.append((place, degrees))

    def jump(self, place, gap, drop, kick=250):
        """A jump: the road stops at the place and goes on `gap` further and `drop` lower; its last sections rise by
        `kick`."""
        self.jumps.append((place, gap, drop, kick))

    def pit_lane(self, start, end, offset=4200, tile='pit'):
        """The pit lane: a second way on the left from one place to another, its middle `offset` from the road's, its
        floor marked as the pits'."""
        self.lanes.append(dict(start=start, end=end, offset=offset, tile=tile, red=True, lift=0))

    def fork(self, start, end, offset=9000, tile='road', lift=0, arch=False):
        """A route on the left. With arch, ease out to maximum separation
        and lift at the midpoint, keeping the mouths almost level."""
        self.lanes.append(dict(start=start, end=end, offset=offset, tile=tile, red=False, lift=lift, arch=arch))

    def _keyed(self, keys, sigma):
        """Values given at places, joined by eased steps along the road, and smoothed."""
        at = sorted((self.s(p), v) for p, v in keys)
        s = np.array([a for a, _ in at])
        v = np.array([b for _, b in at], float)
        t = np.arange(self.count) * self.scale
        if len(at) == 1:
            return np.full(self.count, v[0])
        s = np.concatenate([[s[-1] - self.length], s, [s[0] + self.length]])
        v = np.concatenate([[v[-1]], v, [v[0]]])
        # a monotone cubic through them: slopes are kept from overshooting (Fritsch-Carlson)
        d = np.diff(v) / np.maximum(np.diff(s), 1)
        m = np.zeros(len(v))
        for i in range(1, len(v) - 1):
            if d[i - 1] * d[i] > 0:
                w1, w2 = 2 * (s[i + 1] - s[i]) + (s[i] - s[i - 1]), (s[i + 1] - s[i]) + 2 * (s[i] - s[i - 1])
                m[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i])
        m[0], m[-1] = m[-2], m[1]
        k = np.clip(np.searchsorted(s, t, 'right') - 1, 0, len(s) - 2)
        h = np.maximum(s[k + 1] - s[k], 1)
        u = (t - s[k]) / h
        out = ((2 * u ** 3 - 3 * u ** 2 + 1) * v[k] + (u ** 3 - 2 * u ** 2 + u) * h * m[k] +
               (-2 * u ** 3 + 3 * u ** 2) * v[k + 1] + (u ** 3 - u ** 2) * h * m[k + 1])
        return smooth(out, sigma)

    # ---- the sections ----

    def build(self, start=6):
        """Lays the sections: section 0 is `start` sections before place 0, the start line."""
        n = int(round(self.length / SECTION))
        self.section_length = self.length / n
        height = self._keyed([(float(i), c.h) for i, c in enumerate(self.corners)] + self.height_at, self.rise)
        width = self._keyed(self.width_at, 1500)
        t = np.arange(self.count) * self.scale
        for place, gap, drop, kick in self.jumps:
            a = self.s(place)
            d = (t - a) % self.length
            before = (a - t) % self.length
            height += np.where(before < 5400, kick * (1 - before / 5400) ** 2, 0) * (before > 0)
            # what follows is lower, and comes back up over the rest of the lap (the corners' heights say the rest)
            height -= np.where((d > self.section_length * 1.1) & (d < 30000), drop * (1 - ease(d / 30000)), 0)
        d = np.roll(self.line, -1, 0) - np.roll(self.line, 1, 0)
        heading = np.unwrap(np.arctan2(d[:, 0], d[:, 1]))
        turns = round((heading[-1] - heading[0]) / (2 * math.pi)) * 2 * math.pi
        curve = np.diff(np.append(heading, heading[0] + turns)) / self.scale     # radians a unit, right positive
        curve = smooth(curve, 1500)
        bank = np.clip(np.degrees(np.arctan(curve * 2600)) * self.bank, -self.max_bank, self.max_bank)
        if self.bank_at:
            keys = np.zeros(self.count)
            weight = np.zeros(self.count)
            for place, value in self.bank_at:
                away = np.abs((t - self.s(place) + self.length / 2) % self.length - self.length / 2)
                w = 1 - ease(away / 14000)
                keys += w * value
                weight += w
            bank = bank * (1 - np.clip(weight, 0, 1)) + keys / np.maximum(weight, 1)
        self._height, self._heading, self._width, self._bank, self._curve = height, heading, width, bank, curve

        origin = self.s(0.0) - start * self.section_length
        lines = [(origin + i * self.section_length) for i in range(n + 1)]
        spans = [(lines[i], lines[i + 1], False) for i in range(n)]
        for place, gap, _, _ in self.jumps:
            a = (self.s(place) - origin) % self.length + origin
            kept = []
            for span in spans:
                if a - 1 <= span[0] < a + gap - self.section_length * 0.45:
                    continue
                kept.append(span)
            last = max(i for i, span in enumerate(kept) if span[0] < a)
            kept[last] = (kept[last][0], kept[last][1], True)
            spans = kept
        cache = {}

        def line(at):
            key = round((at % self.length), 3)
            if key not in cache:
                cache[key] = self.line_at(at)
            return cache[key]

        self.sections = []
        for span in spans:
            sec = Section(line(span[0]), line(span[1]))
            sec.place = self.place((span[0] + span[1]) / 2)
            sec.s = (span[0] + span[1]) / 2
            if span[2]:
                sec.flags |= JUMP
            self.sections.append(sec)
        main = len(self.sections)
        for i, sec in enumerate(self.sections):
            sec.prev, sec.next = (i - 1) % main, (i + 1) % main
        self.main = main
        self.start = start
        self.pits = None            # the pit lane's (first section of the road without a wall, the last such)
        for lane in self.lanes:
            self._lane(lane)
        self.lane_sections = self.sections[main:]
        self._number()
        return self

    def _number(self):
        """The game's own numbers for the sections (raceinit.c): along the road, a second way's before the rest of the road."""
        self.numbers, number = [0] * len(self.sections), 0
        for i in range(self.main):
            self.numbers[i] = number
            number += 1
            way = self.sections[i].junction
            if way >= 0 and self.sections[way].flags & JUNCTION_START and self.sections[i - 1].junction != way:
                while way >= self.main:
                    self.numbers[way] = number
                    number += 1
                    way = self.sections[way].next

    def numbered(self, number):
        """The section the game calls `number`."""
        return self.sections[self.numbers.index(number)]

    def sample(self, values, at):
        i = (at % self.length) / self.scale
        k = int(i) % self.count
        a, b = values[k], values[(k + 1) % self.count]
        if values is self._heading and k == self.count - 1:
            b = a
        return a + (b - a) * (i - int(i))

    def point(self, at, side=0.0, up=0.0):
        """A point of the world by the road: `side` units right of its middle, `up` above it."""
        line = self.line_at(at)
        return line.mid + line.out * side + line.up * up

    def line_at(self, at):
        x, z = self.sample(self.line, at)
        h = self.sample(self._height, at)
        heading, bank = self.sample(self._heading, at), math.radians(self.sample(self._bank, at))
        half = self.sample(self._width, at) / 2
        slope = (self.sample(self._height, at + 300) - self.sample(self._height, at - 300)) / 600
        forward = np.array([math.sin(heading), slope, math.cos(heading)])
        forward /= np.linalg.norm(forward)
        flat = np.array([math.cos(heading), 0, -math.sin(heading)])
        level = np.cross(forward, flat)     # up, square to the road
        level /= np.linalg.norm(level)
        out = flat * math.cos(bank) - level * math.sin(bank)
        up = level * math.cos(bank) + flat * math.sin(bank)
        mid = np.array([x, h, z])
        return Line(mid - out * half, mid, mid + out * half, up)

    def _lane(self, p):
        """A second way, as XL's: two sections of the road have no wall on the left, and its first section starts from
        their two left edges; its last one ends on two others."""
        S = self.sections
        a = self.index(p['start'])
        b = self.index(p['end'])
        if b <= a + 8 or b + 1 >= self.main:
            raise ValueError('the second way is too short, or goes over the first section (sections %d to %d)' % (a, b))
        for i in (a, a + 1, b, b + 1):
            if S[i].junction >= 0 or S[i].flags:
                raise ValueError('a second way cannot start or end in section %d' % i)
            S[i].left_open = True
        first = Line(S[a].back.left, (S[a].back.left + S[a + 1].front.left) / 2, S[a + 1].front.left, S[a].back.up)
        last = Line(S[b + 1].front.left, (S[b + 1].front.left + S[b].back.left) / 2, S[b].back.left, S[b].back.up)
        half = 1750.0
        n = b - a - 1
        reach = min(4 + (p['offset'] - 4200) / 1500, n / 2 - 1)     # sections over which it leaves and comes back
        middles = [first.mid]
        for k in range(1, n):
            base = S[a + 1 + k].back
            t = min(k, n - k)
            f = float(ease((t + 0.6) / (reach + 0.6)))
            near = 1750 + 600.0
            off = near + (p['offset'] - near) * f
            rise = p['lift'] * f
            if p.get('arch'):
                u = np.sin(np.pi*k/n)**2
                off += 3900*u
                rise = p['lift'] * u
            middles.append(base.mid - base.out * (off + np.linalg.norm(base.left - base.mid) - 1750) + base.up * rise)
        middles.append(last.mid)
        lines = [first]
        for k in range(1, n):
            base = S[a + 1 + k].back
            ahead = middles[k + 1] - middles[k - 1]
            if k == 1:
                ahead = middles[2] - middles[1]
            if k == n - 1:
                ahead = middles[n - 1] - middles[n - 2]
            ahead = ahead / np.linalg.norm(ahead)
            out = np.cross(base.up, ahead)
            out /= np.linalg.norm(out)
            t = min(k, n - k)
            turn = (1 - float(ease((t + 0.4) / 2.2))) * math.radians(30) * (1 if k < n - k else -1)
            out = out * math.cos(turn) + ahead * math.sin(turn)
            lines.append(Line(middles[k] - out * half, middles[k], middles[k] + out * half, base.up))
        lines.append(last)
        base_index = len(S)
        for k in range(len(lines) - 1):
            sec = Section(lines[k], lines[k + 1])
            sec.flags |= BRANCH
            sec.place = S[min(a + 1 + k, b)].place
            sec.s = S[min(a + 1 + k, b)].s
            sec.lane = p
            sec.prev, sec.next = base_index + k - 1, base_index + k + 1
            sec.tiles = [p['tile']] * 2
            if 1 <= k < len(lines) - 2:
                sec.marks = [PIT_LANE, PIT_LANE] if p['red'] else [0, 0]
            S.append(sec)
        end = len(S) - 1
        S[base_index].flags |= JUNCTION_START
        S[base_index].prev = a + 1
        S[end].flags |= JUNCTION_END
        S[end].next = b + 1
        S[a].junction = S[a + 1].junction = base_index
        S[b].junction = S[b + 1].junction = end
        p['sections'] = S[base_index:]
        if p['red']:
            self.pits = (a, b)

    # ---- finding and marking ----

    def index(self, place):
        """The section of the main way at a place."""
        want = self.s(place)
        away = [abs((s.s - want + self.length / 2) % self.length - self.length / 2) for s in self.sections[:self.main]]
        return int(np.argmin(away))

    def span(self, start, end):
        """The main way's sections from one place to another."""
        a, b = self.index(start), self.index(end)
        while True:
            yield self.sections[a]
            if a == b:
                return
            a = (a + 1) % self.main

    def walls(self, start, end, profile):
        for sec in self.span(start, end):
            sec.profile = profile

    def surface(self, start, end, tile, right=None):
        for sec in self.span(start, end):
            sec.tiles = [tile, right or tile]

    def speed(self, place, side, count=1):
        """Speed-up pads: side 'l', 'r' or 'b' (both), on this many sections."""
        i = self.index(place)
        for k in range(count):
            sec = self.sections[(i + k) % self.main]
            for f, s in ((0, 'l'), (1, 'r')):
                if side in (s, 'b'):
                    sec.marks[f] |= SPEED_UP
                    sec.tiles[f] = 'speed'

    def weapon(self, place, side):
        sec = self.sections[self.index(place)]
        if side in 'lb':
            sec.marks[0] |= WEAPON_LEFT
            sec.tiles[0] = 'weapon'
        if side in 'rb':
            sec.marks[1] |= WEAPON_RIGHT
            sec.tiles[1] = 'weapon'

    def repair_strip(self, start, end, tile='pit'):
        """A left-hand recharge strip on the main road. The right half stays open to racing."""
        for sec in self.span(start, end):
            if sec.marks[0]:
                raise ValueError('repair strip overlaps a pad at %.2f' % sec.place)
            sec.tiles[0] = tile
            sec.marks[0] = PIT_LANE

    def grid(self, tile='grid', line='start', ships=12):
        """Paints the start line and the boxes XL puts its ships in: every second section behind it, by turns left and
        right."""
        self.sections[self.start].tiles = [line, line]
        for i in range(ships):
            sec = self.sections[(self.start - 1 - 2 * i) % self.main]
            sec.tiles[i & 1] = tile

    # ---- checks ----

    def report(self):
        S = self.sections[:self.main]
        turn, issues = [], []
        for i, sec in enumerate(S):
            a, b = sec.heading, S[(i + 1) % len(S)].heading
            h = math.degrees(math.atan2(b[0], b[2]) - math.atan2(a[0], a[2]))
            turn.append((h + 180) % 360 - 180)
            inner = min(np.linalg.norm(sec.front.left - sec.back.left), np.linalg.norm(sec.front.right - sec.back.right))
            if inner < 350 and not sec.flags & JUMP:
                issues.append('section %d (%.2f): inner edge only %d long' % (i, sec.place, inner))
        pitch = [math.degrees(math.asin(s.heading[1])) for s in S]
        mids = np.array([s.centre for s in self.sections])
        for i in range(len(mids)):
            d = np.hypot(mids[:, 0] - mids[i, 0], mids[:, 2] - mids[i, 2])
            for j in np.nonzero(d < 5200)[0]:
                gap = min((j - i) % self.main, (i - j) % self.main)
                if j > i and gap > 8 and i < self.main and j < self.main and abs(mids[i, 1] - mids[j, 1]) < 2300:
                    issues.append('sections %d (%.2f) and %d (%.2f) are %d apart, %d in height' % (
                        i, S[i].place, j, S[j].place, d[j], abs(mids[i, 1] - mids[j, 1])))
                    break
        turn = np.abs(turn)
        lap = sum(np.linalg.norm(S[(i + 1) % len(S)].centre - S[i].centre) for i in range(len(S)))
        text = ('%d sections (%d with the pits), lap %d; turning a section: median %.1f, 75%% %.1f, 90%% %.1f, most %.1f; '
                'pitch %.0f to %.0f; heights %d to %d; spans %d x %d') % (
            len(S), len(self.sections), lap, np.median(turn), np.percentile(turn, 75), np.percentile(turn, 90),
            turn.max(), min(pitch), max(pitch), mids[:, 1].min(), mids[:, 1].max(), np.ptp(mids[:, 0]), np.ptp(mids[:, 2]))
        return text, issues

    def clearance(self, x, z, h=None, below=600, above=2600):
        """How far a point is from the road's edge (negative over the road); with h, only the road about that height."""
        best = 1e9
        for sec in self.sections:
            c = sec.centre
            if h is not None and not c[1] - below < h < c[1] + above:
                continue
            d = math.hypot(c[0] - x, c[2] - z) - np.linalg.norm(sec.back.right - sec.back.left) / 2
            best = min(best, d)
        return best
