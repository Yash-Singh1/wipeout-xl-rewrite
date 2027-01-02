"""Textures: pictures drawn here, brought down to 16 colours of five bits each as the PlayStation shows them.

A picture is an array (height, width, 3), 0-1, while it is painted; Texture() makes it a texture. Nothing is taken from
the games' own art.
"""
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

BAYER = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16 - 0.47


def rgb(text):
    text = text.lstrip('#')
    return np.array([int(text[i:i + 2], 16) / 255 for i in (0, 2, 4)])


class Texture:
    """kind: 'solid'; 'cut' (nothing where alpha is under a half); 'glow' (added to what is behind it: black is nothing).
    colours: 16, or 256 for a large picture. own: a palette no other texture shares (one that moves: see Motion.cycle)."""

    def __init__(self, name, picture, kind='solid', alpha=None, colours=16, dither=0.6, own=False, palette=None):
        self.name, self.kind, self.colours, self.own = name, kind, colours, own
        self.picture = np.clip(np.asarray(picture, float), 0, 1)
        if np.isnan(self.picture).any():
            raise ValueError('%s: not a number in it' % name)
        self.h, self.w = self.picture.shape[:2]
        self.alpha = np.ones((self.h, self.w), bool) if alpha is None else np.asarray(alpha) > 0.5
        if self.w % 4 or self.w > (256 if colours == 16 else 128) or self.h > 256:
            raise ValueError('%s: %d x %d' % (name, self.w, self.h))
        self.pixels, self.palette = quantize(self.picture, self.alpha, kind, colours, dither, palette)

    def show(self):
        c = self.palette[self.pixels]
        out = np.stack([(c & 31) << 3, ((c >> 5) & 31) << 3, ((c >> 10) & 31) << 3], 2).astype(np.uint8)
        return Image.fromarray(out)


def kmeans(points, k, rounds=14):
    """k colours for the points (their own spread first: the farthest from those there are, by turns)."""
    points = points.reshape(-1, 3)
    unique, counts = np.unique((points * 63).round().astype(int), axis=0, return_counts=True)
    data, weight = unique / 63.0, np.sqrt(counts)
    if len(data) <= k:
        return data
    eye = np.array([0.9, 1.1, 0.7])
    data = data * eye
    centres = [data[np.argmax(weight)]]
    away = ((data - centres[0]) ** 2).sum(1)
    for _ in range(k - 1):
        i = int(np.argmax(away * weight))
        centres.append(data[i])
        away = np.minimum(away, ((data - data[i]) ** 2).sum(1))
    centres = np.array(centres)
    for _ in range(rounds):
        near = ((data[:, None] - centres[None]) ** 2).sum(2).argmin(1)
        for j in range(k):
            m = near == j
            if m.any():
                centres[j] = np.average(data[m], axis=0, weights=weight[m])
    return centres / eye


def five(c, blend):
    """A colour as video memory holds it; blend: with the bit that has it added to what is behind."""
    v = np.clip(np.round(np.asarray(c) * 31), 0, 31).astype(int)
    w = v[..., 0] | v[..., 1] << 5 | v[..., 2] << 10
    if blend:
        return np.where(w == 0, 0, w | 0x8000)
    return np.where(w == 0, 0x0421, w)      # black that is not a hole


def quantize(picture, alpha, kind, colours, dither, palette):
    holes = kind == 'cut' and not alpha.all()
    room = colours - (1 if holes else 0)
    if palette is None:
        palette = kmeans(picture[alpha] if holes else picture, room)
    palette = np.asarray(palette, float)[:room]
    h, w = picture.shape[:2]
    pattern = np.tile(BAYER, (h // 4 + 1, w // 4 + 1))[:h, :w, None]
    # as wide a pattern as the colours are apart
    if len(palette) > 1:
        gaps = np.sqrt(((palette[:, None] - palette[None]) ** 2).sum(2) + np.eye(len(palette)) * 9).min(1)
        spread = float(np.median(gaps)) * dither
    else:
        spread = 0
    want = np.clip(picture + pattern * spread, 0, 1)
    pixels = np.zeros((h, w), int)
    flat = want.reshape(-1, 3)
    for i in range(0, len(flat), 8192):
        pixels.reshape(-1)[i:i + 8192] = ((flat[i:i + 8192, None] - palette[None]) ** 2 * [.9, 1.1, .7]).sum(2).argmin(1)
    table = five(palette, kind == 'glow')
    if holes:
        pixels = np.where(alpha, pixels + 1, 0)
        table = np.concatenate([[0], table])
    return pixels, np.concatenate([table, np.zeros(colours - len(table), int)]).astype(int)


# ---- painting ----

def canvas(w, h, colour):
    return np.ones((h, w, 3)) * (rgb(colour) if isinstance(colour, str) else np.asarray(colour, float))


def noise(w, h, scale, seed, octaves=3, stretch=(1, 1), fall=.5):
    """Clouds that meet themselves at the edges, 0-1. scale: how large the largest are, in pixels."""
    rng = np.random.default_rng(seed)
    out, weight, total = np.zeros((h, w)), 1.0, 0.0
    for o in range(octaves):
        nx = max(1, int(round(w / (scale * stretch[0]) * 2 ** o)))
        ny = max(1, int(round(h / (scale * stretch[1]) * 2 ** o)))
        nx, ny = min(nx, w), min(ny, h)
        grid = rng.random((ny, nx))
        x, y = np.arange(w) * nx / w, np.arange(h) * ny / h
        x0, y0 = x.astype(int), y.astype(int)
        fx, fy = x - x0, y - y0
        fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
        g = lambda i, j: grid[np.ix_(j % ny, i % nx)]
        a = g(x0, y0) * (1 - fx) + g(x0 + 1, y0) * fx
        b = g(x0, y0 + 1) * (1 - fx) + g(x0 + 1, y0 + 1) * fx
        out += (a * (1 - fy)[:, None] + b * fy[:, None]) * weight
        total += weight
        weight *= fall
    out /= total
    return (out - out.min()) / max(1e-6, np.ptp(out))


def grain(picture, amount, seed=1):
    rng = np.random.default_rng(seed)
    return np.clip(picture * (1 + (rng.random(picture.shape[:2])[:, :, None] - .5) * 2 * amount), 0, 1)


def mix(a, b, f):
    """a and b mixed by f (0: a), a number or a map."""
    f = np.asarray(f, float)
    if f.ndim == 2:
        f = f[:, :, None]
    b = rgb(b) if isinstance(b, str) else np.asarray(b, float)
    return a * (1 - f) + b * f


def mask(w, h, draw, soft=0.0, over=4):
    """A map drawn with PIL: draw(d) gets a pen whose units are the picture's pixels, with smooth edges."""
    im = Image.new('L', (w * over, h * over), 0)
    draw(Pen(ImageDraw.Draw(im), over))
    if soft:
        im = im.filter(ImageFilter.GaussianBlur(soft * over))
    return np.asarray(im.resize((w, h), Image.BOX), float) / 255


class Pen:
    def __init__(self, d, over):
        self.d, self.k = d, over

    def _s(self, points):
        return [(x * self.k, y * self.k) for x, y in points]

    def poly(self, points, v=255):
        self.d.polygon(self._s(points), fill=v)

    def rect(self, x0, y0, x1, y1, v=255):
        self.d.rectangle([x0 * self.k, y0 * self.k, x1 * self.k - 1, y1 * self.k - 1], fill=v)

    def line(self, points, width=1.0, v=255):
        self.d.line(self._s(points), fill=v, width=max(1, int(round(width * self.k))), joint='curve')

    def disc(self, x, y, r, v=255):
        self.d.ellipse([(x - r) * self.k, (y - r) * self.k, (x + r) * self.k, (y + r) * self.k], fill=v)

    def ring(self, x, y, r, width, v=255):
        self.d.ellipse([(x - r) * self.k, (y - r) * self.k, (x + r) * self.k, (y + r) * self.k], outline=v,
                       width=max(1, int(width * self.k)))


def bevel(picture, height, amount=.5, angle=(-1, -1)):
    """Lights a height map from the top left."""
    gx = np.roll(height, -1, 1) - np.roll(height, 1, 1)
    gy = np.roll(height, -1, 0) - np.roll(height, 1, 0)
    return np.clip(picture * (1 + (gx * -angle[0] + gy * -angle[1])[:, :, None] * -amount), 0, 1)


def panels(w, h, seed, smallest=8, lines=1, cuts=4, tone=.12):
    """Plates of all sizes: (their shades about 1, the height map of the seams between them)."""
    rng = np.random.default_rng(seed)
    shade, seam = np.ones((h, w)), np.ones((h, w))

    def cut(x0, y0, x1, y1, depth):
        ww, hh = x1 - x0, y1 - y0
        if depth <= 0 or max(ww, hh) < smallest * 2 or rng.random() < .12:
            shade[y0:y1, x0:x1] = 1 + (rng.random() - .5) * 2 * tone
            seam[y0:y0 + lines, x0:x1] = 0
            seam[y0:y1, x0:x0 + lines] = 0
            return
        if ww * (0.6 + rng.random() * .8) > hh:
            c = x0 + int(ww * rng.choice([.25, .33, .5, .5, .67, .75]))
            cut(x0, y0, c, y1, depth - 1)
            cut(c, y0, x1, y1, depth - 1)
        else:
            c = y0 + int(hh * rng.choice([.25, .33, .5, .5, .67, .75]))
            cut(x0, y0, x1, c, depth - 1)
            cut(x0, c, x1, y1, depth - 1)
    cut(0, 0, w, h, cuts)
    return shade, seam


def weathered(w, h, colour, seed, streaks=.12, clouds=.12, speck=.05):
    """A painted or bare surface that has been outside: clouds, and streaks along the way it is driven."""
    p = canvas(w, h, colour)
    p = p * (1 + (noise(w, h, 40, seed) - .5)[:, :, None] * 2 * clouds)
    p = p * (1 + (noise(w, h, 5, seed + 1, 2, (1, 14)) - .5)[:, :, None] * 2 * streaks)
    return grain(p, speck, seed + 2)


# ---- lettering of our own: strokes on a grid four wide and six high, with cut corners ----

GLYPHS = {
    'A': [[(0, 6), (0, 1), (1, 0), (4, 0), (4, 6)], [(0, 3.6), (4, 3.6)]],
    'B': [[(0, 0), (3, 0), (4, 1), (4, 2.2), (3.4, 2.8), (4, 3.6), (4, 5), (3, 6), (0, 6), (0, 0)], [(0, 2.8), (3.4, 2.8)]],
    'C': [[(4, 0), (1, 0), (0, 1), (0, 5), (1, 6), (4, 6)]],
    'D': [[(0, 0), (3, 0), (4, 1), (4, 5), (3, 6), (0, 6), (0, 0)]],
    'E': [[(4, 0), (1, 0), (0, 1), (0, 5), (1, 6), (4, 6)], [(0, 2.9), (3.4, 2.9)]],
    'F': [[(4, 0), (1, 0), (0, 1), (0, 6)], [(0, 2.9), (3.4, 2.9)]],
    'G': [[(4, 0), (1, 0), (0, 1), (0, 5), (1, 6), (4, 6), (4, 3), (2.2, 3)]],
    'H': [[(0, 0), (0, 6)], [(4, 0), (4, 6)], [(0, 3), (4, 3)]],
    'I': [[(2, 0), (2, 6)]],
    'J': [[(4, 0), (4, 5), (3, 6), (0, 6), (0, 4.2)]],
    'K': [[(0, 0), (0, 6)], [(4, 0), (1.4, 2.9), (4, 6)], [(0, 2.9), (1.4, 2.9)]],
    'L': [[(0, 0), (0, 5), (1, 6), (4, 6)]],
    'M': [[(0, 6), (0, 0), (2, 2.6), (4, 0), (4, 6)]],
    'N': [[(0, 6), (0, 0), (4, 6), (4, 0)]],
    'O': [[(1, 0), (4, 0), (4, 5), (3, 6), (0, 6), (0, 1), (1, 0)]],
    'P': [[(0, 6), (0, 0), (3, 0), (4, 1), (4, 2.6), (3.4, 3.4), (0, 3.4)]],
    'Q': [[(1, 0), (4, 0), (4, 5), (3, 6), (0, 6), (0, 1), (1, 0)], [(2.6, 4), (4.3, 6.4)]],
    'R': [[(0, 6), (0, 0), (3, 0), (4, 1), (4, 2.6), (3.4, 3.4), (0, 3.4)], [(2, 3.4), (4, 6)]],
    'S': [[(4, 0), (1, 0), (0, 1), (0, 2.9), (4, 2.9), (4, 5), (3, 6), (0, 6)]],
    'T': [[(0, 0), (4, 0)], [(2, 0), (2, 6)]],
    'U': [[(0, 0), (0, 5), (1, 6), (4, 6), (4, 0)]],
    'V': [[(0, 0), (0, 3), (2, 6), (4, 3), (4, 0)]],
    'W': [[(0, 0), (0, 6), (2, 3.6), (4, 6), (4, 0)]],
    'X': [[(0, 0), (4, 6)], [(4, 0), (0, 6)]],
    'Y': [[(0, 0), (0, 2), (1, 3), (3, 3), (4, 2), (4, 0)], [(2, 3), (2, 6)]],
    'Z': [[(0, 0), (4, 0), (0, 6), (4, 6)]],
    '0': [[(1, 0), (4, 0), (4, 5), (3, 6), (0, 6), (0, 1), (1, 0)], [(3, 1.6), (1, 4.4)]],
    '1': [[(1, 0), (2.4, 0), (2.4, 6)]],
    '2': [[(0, 0), (3, 0), (4, 1), (4, 2.9), (0, 2.9), (0, 6), (4, 6)]],
    '3': [[(0, 0), (4, 0), (4, 5), (3, 6), (0, 6)], [(1, 2.9), (4, 2.9)]],
    '4': [[(0, 0), (0, 3.4), (4, 3.4)], [(3, 1.4), (3, 6)]],
    '5': [[(4, 0), (0, 0), (0, 2.6), (3, 2.6), (4, 3.4), (4, 5), (3, 6), (0, 6)]],
    '6': [[(4, 0), (1, 0), (0, 1), (0, 6), (4, 6), (4, 2.9), (0, 2.9)]],
    '7': [[(0, 0), (4, 0), (4, 1), (2, 3.4), (2, 6)]],
    '8': [[(0, 0), (4, 0), (4, 6), (0, 6), (0, 0)], [(0, 2.9), (4, 2.9)]],
    '9': [[(4, 2.9), (0, 2.9), (0, 0), (4, 0), (4, 5), (3, 6), (0, 6)]],
    '-': [[(.6, 3), (3.4, 3)]], '.': [[(1.6, 5.6), (2.2, 5.6)]], '/': [[(0, 6), (4, 0)]], '+': [[(.4, 3), (3.6, 3)], [(2, 1.4), (2, 4.6)]],
    ':': [[(2, 1.4), (2, 2)], [(2, 4.2), (2, 4.8)]], '>': [[(.6, .6), (3.4, 3), (.6, 5.4)]], '<': [[(3.4, .6), (.6, 3), (3.4, 5.4)]],
    ' ': [],
}


def letters(pen, text, x, y, height, weight=.9, width=.62, gap=.24, slant=0.0, v=255):
    """Writes text from its top left corner; returns where it ends. weight: of the strokes, in grid units."""
    unit = height / 6
    across = unit * width / .62 * 1.0
    for c in text:
        for stroke in GLYPHS[c]:
            pts = [(x + (px * across) + (6 - py) * unit * slant, y + py * unit) for px, py in stroke]
            pen.line(pts, weight * unit, v)
        x += (4 + gap * 6) * across
    return x


def text_width(text, height, width=.62, gap=.24):
    return len(text) * (4 + gap * 6) * (height / 6) * width / .62 - gap * 6 * height / 6 * width / .62


def written(w, h, text, height=None, weight=.95, slant=0.0, width=.62, at=None):
    """A map with text in its middle (or from at), `height` high (else as high as fits), and never wider than the picture."""
    height = height or h * .7
    while at is None and text_width(text, height, width) + slant * height > w * .94:
        height *= .97
    x = (w - text_width(text, height, width) - slant * height) / 2 if at is None else at[0]
    y = (h - height) / 2 if at is None else at[1]
    return mask(w, h, lambda p: letters(p, text, x, y, height, weight, width, slant=slant))


def glow(shape, colour, soft=6, core=1.0, strength=1.0):
    """Light from a shape (a map), for a 'glow' texture: its core and the haze about it, fading to nothing."""
    im = Image.fromarray((shape * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(soft))
    haze = np.asarray(im, float) / 255
    c = rgb(colour) if isinstance(colour, str) else np.asarray(colour)
    return np.clip(haze[:, :, None] * c * strength + shape[:, :, None] * core * (c * .5 + .5), 0, 1)


def halo(size, colour, power=2.0, core=.12):
    """A round light, black at its edge."""
    y, x = np.mgrid[0:size, 0:size]
    r = np.hypot(x - size / 2 + .5, y - size / 2 + .5) / (size / 2)
    f = np.clip(1 - r, 0, 1) ** power
    c = rgb(colour) if isinstance(colour, str) else np.asarray(colour)
    return np.clip(f[:, :, None] * c + (np.clip(1 - r / max(core, 1e-3), 0, 1) ** .6)[:, :, None], 0, 1)


# ---- a road's tiles, as XL's are made ----

def shrink(picture, k):
    h, w = picture.shape[:2]
    return picture.reshape(h // k, k, w // k, k, 3).mean((1, 3))


class Tile:
    """A 128 x 128 tile of the track as the game has it. On the road its left edge is the road's side, its right edge the
    road's middle (the right half of the road shows its mirror image), its top the way ahead. With `alpha`, nothing is
    drawn where it is under a half, though the face is as solid to the ships."""

    def __init__(self, name, picture, alpha=None):
        self.name, self.picture = name, np.clip(np.asarray(picture, float), 0, 1)
        self.alpha = None if alpha is None else np.asarray(alpha) > .5
        if self.picture.shape != (128, 128, 3):
            raise ValueError('%s: a tile is 128 x 128' % name)


def on_wall(picture, right=False):
    """A picture as seen on a wall from the road (its top at the wall's top), turned as the game wants a wall's tile. The left
    wall's and, with right, the right one's: the same picture, not its mirror image (for lettering)."""
    turned = np.transpose(np.asarray(picture), (1, 0, 2))
    return turned if right else turned[::-1]
