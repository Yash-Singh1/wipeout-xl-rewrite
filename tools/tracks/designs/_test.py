"""The kit's own check: letters on every kind of face (which way up, which side) and a coloured box by the road."""
from kit import *
from kit.paint import *


def make():
    road = Road([(0, 0, 4000, 0), (0, 40000, 4500, 14000), (40000, 70000, 8000, 10000), (80000, 40000, 5000, 9000),
                 (80000, -30000, 5000, 12000), (40000, -60000, 4000, 12000), (0, -40000, 4000, 14000)])
    road.jump(3.5, 7000, 1500)
    road.pit_lane(5.3, 6.3)
    road.build()
    light = Light()
    t = Track('TEST TRACK', 'test', 1, 0, road, light)
    for name, c in (('road', '#404050'), ('left', '#803030'), ('right', '#308030'), ('roof', '#303080'), ('pit', '#806020'),
                    ('speed', '#2040a0'), ('weapon', '#20a040'), ('start', '#ffffff'), ('grid', '#a0a0a0')):
        p = canvas(128, 128, c)
        p = mix(p, '#ffffff' if name != 'start' else '#000000', written(128, 128, name.upper()[:4]))
        p[:6] = rgb('#ffff00')
        p[:, :6] = rgb('#ff0000')
        t.tile(name, p)
    for s in road.sections:
        s.profile = Profile([(0, 0), (500, 500)], ['left'])
    road.walls(1.6, 2.4, Profile([(0, 0), (200, 1500)], ['right', 'roof'], roof=True))
    road.grid()
    road.speed(1.2, 'l')
    road.speed(1.4, 'r')
    road.weapon(1.5, 'b')
    a = t.texture('letter', mix(canvas(64, 64, '#4060a0'), '#ffffff', written(64, 64, 'F')))
    m = t.model('box')
    m.move(road.point(road.s(0.4), 6000, 0), 0)
    m.box(-800, 800, 0, 1600, -800, 800, a)
    m = t.model('spinner')
    m.pivot = road.point(road.s(0.5), -6000, 1500)
    m.move(m.pivot)
    m.box(-800, 800, -800, 800, -800, 800, a)
    t.motion.spin(m, 'y', 60)
    s = Model('sky')
    k = t.sky_texture('sky', mix(canvas(64, 64, '#3060c0'), '#a0c0ff', noise(64, 64, 20, 3)))
    s.lathe([(20000, -4000), (20000, 9000), (0, 14000)], 16, k, 1.0)
    for p in s.polygons:
        p.points = p.points[::-1]
        p.uv = p.uv[::-1]
    t.sky = [s]
    return t
