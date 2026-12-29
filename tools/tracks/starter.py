"""A small, self-contained course. Edit the plan first, then place the scenery."""
from kit import Light, Profile, Road, Track, corners, place, roads, sky
from kit.paint import on_wall


def horizon(azimuth, elevation, u, v):
    image = sky.gradient(elevation, [(-8, '194364'), (0, 'f48c59'), (6, 'f5c594'), (25, '788bb4'), (42, '373d73')])
    image[sky.disc(azimuth, elevation, (32, 8), 5) < 1] = (1, .95, .75)
    return image


def make():
    # (east, north, height, bend radius) in thousands of units. The long
    # run into the line gives all twelve ships room on the starting grid.
    road = Road(corners(
        (0, 0, 0, 0, 'grid'), (0, 65, 0, 18, 'beacon'), (50, 95, 5, 18),
        (100, 95, 5, 13), (125, 60, 1, 15, 'quay'), (125, -45, -3, 18),
        (80, -85, 0, 14), (30, -65, 4, 12), (0, -65, 0, 17)))
    road.pit_lane(4.24, 4.77)
    road.build()
    track = Track('BREAKWATER', 'breakwater', 1, 100, road, Light())
    track.text = 'NORTH SEA  TIDAL STATION'
    track.seconds = (20, 20, 20)

    roads.set_of(track, '535568', 'ff713b', 'ffe5ac', plates=3)
    track.tile('rail', on_wall(roads.hazard(128, 128, 'ffa049', '293254', stripe=44)))
    rail = Profile([(0, 0), (180, 640)], ['rail'])
    for section in road.sections:
        section.profile = rail
    roads.lay(road)
    road.grid()
    for at, side in [(0.44, 'b'), (1.23, 'r'), (2.65, 'l'), (4.54, 'r'), (6.2, 'r'), (8.15, 'b')]:
        road.speed(at, side)
    for at, side in [(0.73, 'l'), (2.2, 'r'), (3.8, 'b'), (5.45, 'l'), (7.5, 'r')]:
        road.weapon(at, side)

    sky.panorama(track, horizon, columns=12, rows=3)
    steel = track.texture('steel', roads.surface('7596a5', 7, plates=3)[::2, ::2])
    # A short run of tidal gates marks the approach to the repair lane.
    for i, at in enumerate(['grid', 'quay', 'quay+6500', 'quay+13000']):
        m = track.model('gate%d' % i).frame(*place.frame(road, at))
        for x in (-3050, 3050):
            m.box(x-500, x+500, -4800, 4100, -600, 600, steel, taper=.6)
        m.box(-3500, 3500, 3300, 3900, -500, 500, steel)
        m.box(-2300, 2300, 3370, 3550, -560, -510, colour=(1, .47, .1), lit=False)

    # The rotating beam needs a fixed pivot at the top of the tower.
    base = road.point(road.s('beacon'), -7200, 0)
    tower = track.model('tower').move(base)
    tower.box(-1300, 1300, -6000, 5500, -1300, 1300, steel, taper=.5)
    pivot = base + (0, 5900, 0)
    beam = track.model('beacon', pivot=pivot).move(pivot)
    beam.box(-1900, 1900, -300, 300, -350, 350, colour=(1, .72, .22), lit=False)
    track.motion.spin(beam, 'y', 120)
    return track
