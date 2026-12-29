"""The tiles every road has, in a track's own colours, made the way XL's are: a worn surface with its markings: slanted
blocks along the sides, arrow heads across the middle, so that they run past as the ship goes."""
import numpy as np

from .paint import bevel, canvas, grain, mask, mix, noise, panels, rgb, weathered

N = 128


def surface(base, seed, plates=0, streaks=.14, clouds=.14, seam='#101014', seams=.55, lane=.12, speck=.05, lines=1):
    """The road without markings. plates: how often it is cut into plates (0: poured in one)."""
    p = weathered(N, N, base, seed, streaks, clouds, speck)
    if plates:
        shade, cut = panels(N, N, seed + 5, 14, lines, plates, .07)
        p = p * shade[:, :, None]
        p = bevel(p, cut, .22)
        p = mix(p, seam, (1 - cut) * seams)
    # darker where the ships go
    x = np.arange(N) / N
    p = p * (1 - lane * np.exp(-((x - .55) / .22) ** 2))[None, :, None]
    # a joint across, where one section meets the next
    p[0:1] *= .8
    return p


def worn(shape, seed, wear=.35):
    """Paint that has come off in places."""
    n = noise(N, N, 9, seed, 3, (1, 2.5))
    return shape * np.clip(1.25 - (n > 1 - wear * .55) * .75 - wear * .25, 0, 1)


def slanted(p, x0, x1, colour, seed, top=.12, height=.62, slant=.22, wear=.35, v=1.0):
    """The block along the road's side."""
    m = mask(N, N, lambda d: d.poly([(x0 * N, top * N), (x1 * N, (top + slant) * N), (x1 * N, (top + slant + height) * N),
                                     (x0 * N, (top + height) * N)]))
    return mix(p, colour, worn(m, seed, wear) * v)


def arrow_foot(p, colour, seed, height=.26, wear=.3):
    """The lower part of an arrow head over the road's middle, at the tile's foot; arrow_head goes on in the next."""
    m = mask(N, N, lambda d: d.poly([(0, N), (N, (1 - height) * N), (N, N)]))
    return mix(p, colour, worn(m, seed, wear))


def arrow_head(p, colour, seed, height=.4, wear=.3):
    m = mask(N, N, lambda d: d.poly([(0, 0), (N, 0), (N, height * N * .2), (0, height * N)]))
    return mix(p, colour, worn(m, seed, wear))


def edge(p, colour, width=.05, at=0.0, seed=1, wear=.2):
    m = mask(N, N, lambda d: d.rect(at * N, 0, (at + width) * N, N))
    return mix(p, colour, worn(m, seed, wear))


def set_of(track, base, accent, second, seed=1, side=None, mark='#d8d4c0', dark='#16161c', **more):
    """The road's five tiles, road .. road5: blocks (road), blocks and a line in the second colour (road2), the foot of an
    arrow (road3), its head (road4), and the plain surface (road5); then the start line, the grid's box and the pads."""
    surf = lambda k: surface(base, seed + k * 10, **more)
    side = side or accent
    track.tile('road', slanted(surf(0), 0, .24, side, seed))
    p = slanted(surf(1), 0, .24, second, seed + 1)
    track.tile('road2', edge(p, second, .07, .9, seed + 2))
    track.tile('road3', arrow_foot(slanted(surf(2), 0, .24, side, seed + 3), dark, seed + 4))
    track.tile('road4', arrow_head(surf(3), dark, seed + 5))
    track.tile('road5', surf(4))
    track.tile('start', start(mark, dark, seed + 6))
    track.tile('grid', grid(surf(5), mark, accent, seed + 7))
    track.tile('speed', speed_pad(seed + 8))
    track.tile('weapon', weapon_pad(seed + 9))
    track.tile('pit', pit(seed + 10))


PATTERN = ['road', 'road3', 'road4', 'road', 'road2', 'road']


def lay(road, start=None, end=None, pattern=PATTERN, sections=None):
    """Lays tiles in a repeating order along the road (all of it, or from one place to another), but on marks."""
    for i, sec in enumerate(sections or (road.sections[:road.main] if start is None else road.span(start, end))):
        sec.tiles = [pattern[i % len(pattern)]] * 2


def start(mark, dark, seed):
    y, x = np.mgrid[0:N, 0:N]
    check = ((x // 32 + y // 32) % 2).astype(float)
    p = mix(canvas(N, N, dark), mark, check * .92)
    p = p * (.86 + .28 * noise(N, N, 12, seed)[:, :, None])
    return grain(p, .07, seed)


def grid(p, mark, accent, seed):
    m = mask(N, N, lambda d: (d.rect(18, 10, 110, 118), d.rect(27, 19, 101, 128, 0)))
    p = mix(p * .8, mark, worn(m, seed, .2))
    m = mask(N, N, lambda d: [d.poly([(34, 52 + k * 24), (64, 34 + k * 24), (94, 52 + k * 24), (94, 62 + k * 24), (64, 44 + k * 24),
                                      (34, 62 + k * 24)]) for k in range(3)])
    return mix(p, accent, worn(m, seed + 1, .3) * .9)


def speed_pad(seed):
    """(the game colours it blue)"""
    p = canvas(N, N, '#3c3c44') * (.8 + .4 * noise(N, N, 16, seed)[:, :, None])
    m = mask(N, N, lambda d: [d.poly([(8, 60 + k * 42), (64, 12 + k * 42), (120, 60 + k * 42), (120, 82 + k * 42), (64, 36 + k * 42),
                                      (8, 82 + k * 42)]) for k in range(-1, 3)])
    lit = canvas(N, N, '#ffffff') * (.82 + .3 * noise(N, N, 5, seed + 1, 2)[:, :, None])
    y, x = np.mgrid[0:N, 0:N]
    lit = lit * (.72 + .28 * ((x // 4 + y // 4) % 2))[:, :, None]
    p = p * (1 - m[:, :, None]) + lit * m[:, :, None]
    e = mask(N, N, lambda d: (d.rect(0, 0, 4, N), d.rect(N - 4, 0, N, N)))
    return mix(p, '#e0e0e8', e * .8)


def weapon_pad(seed):
    """(the game colours it green)"""
    p = canvas(N, N, '#34343c') * (.8 + .4 * noise(N, N, 16, seed)[:, :, None])
    m = mask(N, N, lambda d: (d.poly([(10, 10), (44, 10), (64, 42), (84, 10), (118, 10), (82, 64), (118, 118), (84, 118), (64, 86),
                                      (44, 118), (10, 118), (46, 64)]), d.disc(64, 64, 13, 0)))
    lit = canvas(N, N, '#ffffff') * (.8 + .3 * noise(N, N, 5, seed + 1, 2)[:, :, None])
    y, x = np.mgrid[0:N, 0:N]
    lit = lit * (.72 + .28 * ((x // 4 + y // 4) % 2))[:, :, None]
    p = p * (1 - m[:, :, None]) + lit * m[:, :, None]
    e = mask(N, N, lambda d: (d.rect(0, 0, N, 4), d.rect(0, N - 4, N, N)))
    return mix(p, '#e0e0e8', e * .8)


def pit(seed):
    """(the game colours it red)"""
    p = weathered(N, N, '#b8b8b8', seed, .15, .2)
    m = mask(N, N, lambda d: [d.poly([(20, 66 + k * 64), (64, 30 + k * 64), (108, 66 + k * 64), (108, 84 + k * 64), (64, 48 + k * 64),
                                      (20, 84 + k * 64)]) for k in range(-1, 2)])
    return mix(p, '#ffffff', m * .9) * (1 - .55 * (1 - m[:, :, None]))


def hazard(w, h, a='#e0b020', b='#17171b', stripe=16, seed=3, wear=.3):
    """Slanted stripes, as a picture of any size."""
    y, x = np.mgrid[0:h, 0:w]
    m = (((x + y) // stripe) % 2).astype(float)
    p = mix(canvas(w, h, b), a, m * (1 - wear * (noise(w, h, 7, seed, 3) > .72)))
    return grain(p * (.85 + .3 * noise(w, h, 20, seed + 1)[:, :, None]), .05, seed)
