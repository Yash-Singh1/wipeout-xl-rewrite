"""The track kit: see tools/tracks/README.md."""
from .files import Motion, write
from .layout import Profile, Road, circle, corners, helix
from .mesh import Light, Model, strut, unit, V
from .paint import Texture, Tile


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

    def tile(self, name, picture):
        self.tiles.append(Tile(name, picture))
        return name

    def texture(self, name, picture, **more):
        t = Texture(name, picture, **more)
        self.textures.append(t)
        return t

    def sky_texture(self, name, picture, **more):
        t = Texture(name, picture, **more)
        self.sky_textures.append(t)
        return t

    def model(self, name, light=True, pivot=None):
        m = Model(name, self.light if light is True else light, pivot)
        self.models.append(m)
        return m
