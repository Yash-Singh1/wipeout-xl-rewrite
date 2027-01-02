"""The track kit: see tools/tracks/README.md."""
import numpy as np

from .files import Motion, write
from .layout import Profile, Road, circle, corners, helix
from .mesh import Light, Model, strut, unit, V
from .paint import Texture, Tile, kmeans, quantize


class Track:
    """All a track is made of; tools/tracks/build.py writes it."""

    def __init__(self, name, model_name, ship_class, order, road, light):
        self.name, self.model_name, self.ship_class, self.order = name, model_name, ship_class, order
        self.road, self.light = road, light     # ship_class: 0 Vector, 1 Venom, 2 Rapier, 3 Phantom
        self.tiles, self.textures, self.models = [], [], []
        self.sky, self.sky_textures, self.sky_height = [], [], 0
        self.opening_view = None                # section index, heading in degrees, height above the road
        self.motion = Motion()
        self.seconds = (25, 25, 25)             # each gate's, measured with tools/checkpoint_times.py
        self.text = ''                          # a line about it in the menu
        self.weather = 0                        # 1 rain, 2 snow
        self.menu_landmarks = None              # optional (model, road, project) callback
        self.menu_colours = ((.5, .5, .5), (.3, .3, .3), (.8, .8, .8), (1, .8, .1))

    def tile(self, name, picture, alpha=None):
        self.tiles.append(Tile(name, picture, alpha))
        return name

    def texture(self, name, picture, **more):
        t = Texture(name, picture, **more)
        self.textures.append(t)
        return t

    def flipbook(self, name, pictures, ticks, kind='solid'):
        """Share one texture and palette across every frame of a small looping sprite."""
        pictures = np.clip(np.asarray(pictures, float), 0, 1)
        if pictures.ndim != 4 or pictures.shape[-1] != 3 or not 2 <= len(pictures) <= 256:
            raise ValueError('flipbook needs 2..256 equally sized RGB pictures')
        if not isinstance(ticks, int) or not 1 <= ticks <= 65535 or kind not in ('solid', 'glow'):
            raise ValueError('flipbook needs 1..65535 ticks per picture and a solid or glow texture')
        if pictures.shape[2] % 8 or not pictures.shape[1] or not pictures.shape[2] or not np.isfinite(pictures).all():
            raise ValueError('flipbook needs nonempty, finite pictures with width a multiple of 8')
        palette = kmeans(pictures, 16 if kind == 'solid' else 15)
        if kind == 'glow':
            palette = np.vstack([np.zeros(3), palette])
        t = self.texture(name, pictures[0], own=True, palette=palette, kind=kind, dither=.2)
        frames = []
        for picture in pictures:
            pixels, _ = quantize(picture, t.alpha, kind, 16, .2, palette)
            frames.append((pixels[:, 0::2] | pixels[:, 1::2] << 4).astype(np.uint8).tobytes())
        self.motion.items.append(dict(kind=6, name='', a=t, b=ticks, c=t.w // 4 | t.h << 16, keys=frames))
        return t

    def sky_texture(self, name, picture, **more):
        t = Texture(name, picture, **more)
        self.sky_textures.append(t)
        return t

    def model(self, name, light=True, pivot=None):
        m = Model(name, self.light if light is True else light, pivot)
        self.models.append(m)
        return m
