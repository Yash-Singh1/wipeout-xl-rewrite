#!/usr/bin/env python3
"""Draws assets/fonts/lettering.ttf, the outline font of the debug console's headings.

The letters follow the game's 16-line font (drfonts.cmp on the PlayStation disc). Each one is laid out on that
font's pixel grid, where upright strokes are 5 pixels wide and level ones 4, and is built from straight strokes
joined by quarter turns. What the pixel grid forced on single letters is evened out: the T's stem is centred, the
halves of X and 8 match, and the stems in the middle of W and Y are as wide as the others. The grey rim of the
game's pixels is left off. Every edge lies TRIM inside the lit pixels, so the letters keep the weight they appear
to have.

For many small sizes the font also holds copies whose level bars lie on whole pixels. They are in the private use
area, where platform/debug_ui.cpp finds them by the same numbers (FITTED, fitted_code).

Needs fontTools and skia-pathops. usage: gen_lettering.py [OUT.ttf]"""
import bisect
import sys
from pathlib import Path

import pathops
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.basePen import BasePen
from fontTools.pens.cu2quPen import Cu2QuPen
from fontTools.pens.ttGlyphPen import TTGlyphPen

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'assets' / 'fonts' / 'lettering.ttf'

HEIGHT = 16
UPRIGHT, LEVEL = 5, 4
TRIM = 0.3
GAP = 1.5       # between the ink of two letters
CUT = 1.25      # between a stem and the end of a bar that stops short of it
SPACE = 8
UNIT = 64       # font units to a pixel of the finished letter
SCALE = 100     # pathops works in single precision: keep its coordinates large
BEND = 0.66     # handle length of a quarter turn (0.5523 is a circle's)
FITTED = range(6, 41)  # the heights in pixels that may have fitted copies

# Quarter turns: the radii (across, down) of the outer and of the inner edge.
WIDE = (7, 7, 2.75, 2.75)    # O, C, D
TIGHT = (6, 4.75, 1.25, 1)   # S, E, the lower half of A
SQUARE = (0, 0, 0, 0)
NOTCH = (6.5, 7, 2.75, 3)    # where two turns meet back to back: K, M, W
VEE = (8, 10, 3, 5)
CROSS = (8, 8, 3, 3)
WYE = (8, 9.5, 3, 3.5)
EIGHT = (7.75, 5, 2, 1)
WAIST = (5.5, 4.5, 2, 1)


def finished(v):
    """A place on the grid, in the finished letter: the trimmed letters fill the line again."""
    return (v - TRIM) * HEIGHT / (HEIGHT - 2 * TRIM)


def fitted_code(pixels, char):
    return 0xE000 + (pixels - FITTED[0]) * 64 + ord(char) - 0x20


class Outline:
    def __init__(self, x, y):
        self.path = pathops.Path()
        self.path.moveTo(x * SCALE, y * SCALE)
        self.at = (x, y)

    def to(self, x, y):
        if abs(x - self.at[0]) > 1e-9 or abs(y - self.at[1]) > 1e-9:
            self.path.lineTo(x * SCALE, y * SCALE)
        self.at = (x, y)
        return self

    def turn(self, x, y, level_first, bend=BEND):
        """A quarter turn from here to (x, y), leaving level or upright."""
        x0, y0 = self.at
        if abs(x - x0) < 1e-6 or abs(y - y0) < 1e-6:
            return self.to(x, y)
        if level_first:
            a, b = (x0 + bend * (x - x0), y0), (x, y - bend * (y - y0))
        else:
            a, b = (x0, y0 + bend * (y - y0)), (x - bend * (x - x0), y)
        self.path.cubicTo(*(v * SCALE for v in (*a, *b, x, y)))
        self.at = (x, y)
        return self

    def close(self):
        self.path.close()
        return self.path


def union(*paths):
    whole = paths[0]
    for path in paths[1:]:
        whole = pathops.op(whole, path, pathops.PathOp.UNION)
    return whole


def minus(a, b):
    return pathops.op(a, b, pathops.PathOp.DIFFERENCE)


def mirror(path, width):
    return path.transform(-1, 0, 0, 1, width * SCALE, 0)


def invert(path):
    return path.transform(1, 0, 0, -1, 0, HEIGHT * SCALE)


def box(x0, y0, x1, y1, turns=(SQUARE,) * 4, hole=False):
    """A rectangle with its corners turned (top left, top right, bottom right, bottom left), or the hole in one."""
    edge = -TRIM if hole else TRIM
    x0, y0, x1, y1 = x0 + edge, y0 + edge, x1 - edge, y1 - edge
    radii = []
    for turn in turns:
        across, down = turn[2:] if hole else turn[:2]
        radii.append((max(across - edge, 0), max(down - edge, 0)) if across or down else (0, 0))
    tl, tr, br, bl = radii
    return (Outline(x0 + tl[0], y0).to(x1 - tr[0], y0).turn(x1, y0 + tr[1], True)
            .to(x1, y1 - br[1]).turn(x1 - br[0], y1, False)
            .to(x0 + bl[0], y1).turn(x0, y1 - bl[1], True)
            .to(x0, y0 + tl[1]).turn(x0 + tl[0], y0, False).close())


def ring(x0, y0, x1, y1, turns=(WIDE,) * 4, side=UPRIGHT):
    return minus(box(x0, y0, x1, y1, turns), box(x0 + side, y0 + LEVEL, x1 - side, y1 - LEVEL, turns, True))


def disc(x, y, r=1.75):
    return (Outline(x, y - r).turn(x + r, y, True, .5523).turn(x, y + r, False, .5523)
            .turn(x - r, y, True, .5523).turn(x, y - r, False, .5523).close())


def stroke(points, turns=()):
    """A stroke along the middle line through `points`, level and upright in turn, with a turn at each inner point."""
    half = {True: LEVEL / 2 - TRIM, False: UPRIGHT / 2 - TRIM}
    ways = [((b[0] > a[0]) - (b[0] < a[0]), (b[1] > a[1]) - (b[1] < a[1])) for a, b in zip(points, points[1:])]

    def side(sign):
        normals = [(-dy * sign, dx * sign) for dx, dy in ways]

        def end(point, way, normal, inward):
            h = half[way[1] == 0]
            return point[0] + normal[0] * h + way[0] * TRIM * inward, point[1] + normal[1] * h + way[1] * TRIM * inward

        corners = []
        for i, turn in enumerate(turns):
            a, b, na, nb = ways[i], ways[i + 1], normals[i], normals[i + 1]
            ha, hb = half[a[1] == 0], half[b[1] == 0]
            x = points[i + 1][0] + na[0] * ha + nb[0] * hb
            y = points[i + 1][1] + na[1] * ha + nb[1] * hb
            if na[0] * b[0] + na[1] * b[1] < 0:
                across, down = max(turn[0] - TRIM, 0), max(turn[1] - TRIM, 0)
            else:
                across, down = (turn[2] + TRIM, turn[3] + TRIM) if turn[2] or turn[3] else (0, 0)
            before, after = (across, down) if a[0] else (down, across)
            corners.append(((x - a[0] * before, y - a[1] * before), (x + b[0] * after, y + b[1] * after), bool(a[0])))
        return end(points[0], ways[0], normals[0], 1), corners, end(points[-1], ways[-1], normals[-1], -1)

    (start, there, stop), (back_end, back, back_start) = side(1), side(-1)
    outline = Outline(*start)
    for a, b, level in there:
        outline.to(*a).turn(*b, level)
    outline.to(*stop).to(*back_start)
    for a, b, level in reversed(back):
        outline.to(*b).turn(*a, not level)
    return outline.to(*back_end).close()


def stem(x, y0=0, y1=HEIGHT):
    return box(x, y0, x + UPRIGHT, y1)


def bar(y, x0, x1):
    return box(x0, y, x1, y + LEVEL)


def arch(x0, x1, left=WIDE, right=WIDE):
    return stroke([(x0 + 2.5, 16), (x0 + 2.5, 2), (x1 - 2.5, 2), (x1 - 2.5, 16)], [left, right])


def letters():
    """Each character's width on the grid and its outline."""
    s = stroke([(17, 2), (2.5, 2), (2.5, 8), (14.5, 8), (14.5, 14), (0, 14)], [TIGHT] * 4)
    l = stroke([(2.5, 0), (2.5, 14), (16, 14)], [WIDE])
    n = union(arch(0, 16), disc(8, HEIGHT - TRIM - 1.75))
    m = union(arch(0, 16, WIDE, NOTCH), arch(11, 27, NOTCH, WIDE), disc(8, HEIGHT - TRIM - 1.75))
    o = ring(0, 0, 23, 16)
    cross = union(*(stroke([(x, y), (11.5, y), (11.5, 10 if y < 8 else 6)], [CROSS]) for x in (0, 23) for y in (2, 14)))
    gap = box(-2, 4, 10.5, 6, (SQUARE, (0, 0, 2.5, 1.5), (0, 0, 1, .5), SQUARE), True)
    three = minus(minus(box(0, 0, 16, 16, (SQUARE, WIDE, WIDE, SQUARE)), gap), invert(gap))
    return {
        'A': (24, stroke([(0, 2), (21.5, 2), (21.5, 14), (2.5, 14), (2.5, 8), (19 - CUT, 8)], [WIDE, WIDE, TIGHT, TIGHT])),
        'B': (23, stroke([(2.5, 0), (2.5, 14), (20.5, 14), (20.5, 6), (5 + CUT, 6)], [WIDE, TIGHT, TIGHT])),
        'C': (16, stroke([(16, 2), (2.5, 2), (2.5, 14), (16, 14)], [WIDE, WIDE])),
        'D': (23, stroke([(2.5, 16), (2.5, 2), (20.5, 2), (20.5, 14), (5 + CUT, 14)], [WIDE] * 3)),
        'E': (23, stroke([(5 + CUT, 8), (20.5, 8), (20.5, 2), (2.5, 2), (2.5, 14), (23, 14)], [TIGHT, TIGHT, WIDE, WIDE])),
        'F': (16, union(stroke([(16, 2), (2.5, 2), (2.5, 16)], [WIDE]), bar(8, 2, 16))),
        'G': (24, stroke([(24, 2), (2.5, 2), (2.5, 14), (21.5, 14), (21.5, 8), (5 + CUT, 8)], [WIDE, WIDE, TIGHT, TIGHT])),
        'H': (17, union(stem(0), stem(12), bar(6, 2, 15))),
        'I': (6, box(0, 0, 6, 16)),
        'J': (16, mirror(l, 16)),
        'K': (16, union(stem(0), stroke([(13.5, 0), (13.5, 8), (2, 8)], [NOTCH]),
                        stroke([(13.5, 16), (13.5, 8), (2, 8)], [NOTCH]))),
        'L': (16, l),
        'M': (27, m),
        'N': (16, n),
        'O': (23, o),
        'P': (23, stroke([(2.5, 16), (2.5, 2), (20.5, 2), (20.5, 10), (5 + CUT, 10)], [WIDE, TIGHT, TIGHT])),
        'Q': (25, union(ring(2, 0, 25, 16), bar(12, 0, 12))),
        'R': (23, stroke([(2.5, 16), (2.5, 2), (20.5, 2), (20.5, 8), (7.5 + CUT, 8), (7.5 + CUT, 14), (23, 14)],
                         [WIDE] + [TIGHT] * 4)),
        'S': (17, s),
        'T': (16, union(bar(0, 0, 16), stem(5.5, 1))),
        'U': (16, invert(n)),
        'V': (16, stroke([(2.5, 0), (2.5, 14), (13.5, 14), (13.5, 0)], [VEE, VEE])),
        'W': (27, invert(mirror(m, 27))),
        'X': (23, cross),
        'Y': (16, union(stroke([(2.5, 0), (2.5, 9.75), (13.5, 9.75), (13.5, 0)], [WYE, WYE]),
                        stem(5.5, 9), disc(8, TRIM + 1.75))),
        'Z': (17, mirror(s, 17)),
        '0': (23, o),
        '1': (9, stroke([(0, 2), (6.5, 2), (6.5, 16)], [WIDE])),
        '2': (17, stroke([(0, 2), (14.5, 2), (14.5, 8), (2.5, 8), (2.5, 14), (17, 14)], [TIGHT] * 3 + [SQUARE])),
        '3': (16, three),
        '4': (17, union(stroke([(2.5, 0), (2.5, 11), (17, 11)], [WIDE]), stem(9, 5))),
        '5': (17, s),
        '6': (17, stroke([(17, 2), (2.5, 2), (2.5, 14), (14.5, 14), (14.5, 7), (2, 7)], [WIDE, TIGHT, TIGHT, TIGHT])),
        '7': (17, union(stroke([(0, 2), (11.5, 2), (11.5, 16)], [WIDE]), bar(6, 5, 17))),
        '8': (21, union(ring(0, 0, 21, 10, (EIGHT, EIGHT, WAIST, WAIST), 5.5),
                        ring(0, 6, 21, 16, (WAIST, WAIST, EIGHT, EIGHT), 5.5))),
        '9': (24, stroke([(21.5, 16), (21.5, 2), (2.5, 2), (2.5, 10), (19 - CUT, 10)], [WIDE, TIGHT, TIGHT])),
        ':': (6, union(bar(3, 0, 6), bar(8, 0, 6))),
        '.': (6, bar(12, 0, 6)),
        '-': (9, bar(6, 0, 9)),  # (the game has none)
    }


def fitted(pixels):
    """Where the edges of the three level bars go when the letters are `pixels` tall, so that each lies on whole
    pixels: the edges before and after. None when that would change the letters' weight too much."""
    before = [finished(v) for v in (TRIM, 4 - TRIM, 6 + TRIM, 10 - TRIM, 12 + TRIM, HEIGHT - TRIM)]
    thick = before[1] * pixels / HEIGHT
    gap = (pixels - 3 * thick) / 2
    small = pixels < 16  # (here one gap may be a pixel taller than the other, as in the game's 12-line letters)

    def cost(t):
        return (t - thick) ** 2 / thick + ((pixels - 3 * t) / 2 - gap) ** 2 / gap

    t = min((t for t in range(1, pixels) if pixels - 3 * t >= 2 and (small or (pixels - 3 * t) % 2 == 0)), key=cost)
    if not small and abs(t - thick) > .06 * thick:
        return None
    upper = (pixels - 3 * t) // 2
    return before, [v * HEIGHT / pixels for v in (0, t, t + upper, 2 * t + upper, pixels - t, pixels)]


def between(v, before, after):
    i = min(max(bisect.bisect_right(before, v) - 1, 0), len(before) - 2)
    return after[i] + (v - before[i]) * (after[i + 1] - after[i]) / (before[i + 1] - before[i])


class Placed(BasePen):
    """Passes an outline on with each of its points moved."""
    def __init__(self, out, place):
        super().__init__(None)
        self.out, self.place = out, place

    def _moveTo(self, p):
        self.out.moveTo(self.place(p))

    def _lineTo(self, p):
        self.out.lineTo(self.place(p))

    def _curveToOne(self, a, b, c):
        self.out.curveTo(self.place(a), self.place(b), self.place(c))

    def _closePath(self):
        self.out.closePath()


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else OUT
    em = HEIGHT * UNIT
    glyphs = {'.notdef': TTGlyphPen(None).glyph(), 'space': TTGlyphPen(None).glyph()}
    metrics = {'.notdef': (SPACE * UNIT, 0), 'space': (SPACE * UNIT, 0)}
    cmap = {32: 'space'}
    # (anticlockwise on the grid, which runs downwards, is clockwise in the font)
    shapes = {c: (w, pathops.simplify(p, clockwise=False)) for c, (w, p) in letters().items()}

    def add(code, width, path, before, after):
        def place(p):
            x, y = finished(p[0] / SCALE), between(finished(p[1] / SCALE), before, after)
            return x * UNIT, (HEIGHT - y) * UNIT

        name = 'uni%04X' % code
        pen = TTGlyphPen(None)
        path.draw(Placed(Cu2QuPen(pen, 1.0), place))
        glyphs[name] = pen.glyph()
        glyphs[name].recalcBounds(None)
        metrics[name] = (round((finished(width - TRIM) + GAP) * UNIT), glyphs[name].xMin)
        cmap[code] = name
        return name

    for char, (width, path) in shapes.items():
        cmap[ord(char.lower())] = add(ord(char), width, path, (0, HEIGHT), (0, HEIGHT))
        for pixels in FITTED:
            if fitted(pixels):
                add(fitted_code(pixels, char), width, path, *fitted(pixels))

    font = FontBuilder(em, isTTF=True)
    font.setupGlyphOrder(list(glyphs))
    font.setupCharacterMap(cmap)
    font.setupGlyf(glyphs)
    font.setupHorizontalMetrics(metrics)
    font.setupHorizontalHeader(ascent=em, descent=0)
    font.setupNameTable({'familyName': 'XL Lettering', 'styleName': 'Regular'})
    font.setupOS2(sTypoAscender=em, sTypoDescender=0, sTypoLineGap=0, usWinAscent=em, usWinDescent=0, sCapHeight=em)
    font.setupPost()
    font.font['head'].created = font.font['head'].modified = 3880656000  # (the same file every time)
    font.font.recalcTimestamp = False
    font.save(str(out))
    print('wrote', out)


if __name__ == '__main__':
    main()
