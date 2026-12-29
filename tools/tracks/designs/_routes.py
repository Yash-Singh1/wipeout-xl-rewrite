"""Course plans in thousands of game units. A numbered bend also locates its art and racing line."""
from kit import Road, corners, helix


def circuit(scale, plan, **options):
    # Keep lane width and jump length in ship units while adjusting lap time.
    return Road([c._replace(x=c.x*scale, z=c.z*scale, r=c.r*scale) for c in plan], **options)


def karman():
    # Two opposing lobes. First skim underneath the transfer bridge heading east,
    # then come back south over the same spot, looking down at Earth.
    r = circuit(0.87, corners(
        (0, 0, 0, 0, 'grid'), (0, 31, 0, 17), (16, 53, -3, 12), (14, 72, -5, 10),
        (30, 88, -6, 13), (88, 88, -6, 12, 'under'), (120, 88, -4, 12),
        (145, 109, 1, 10), (165, 102, 4, 7), (182, 112, 5, 9), (187, 150, 8, 16),
        (166, 173, 10, 10), (148, 155, 8, 4.9), (127, 156, 7, 15),
        (103, 184, 9, 8), (74, 178, 9, 12), (69, 150, 6, 11), (88, 132, 6, 12),
        (88, 88, 5, 0, 'over'), (88, 60, 1, 14), (109, 39, -3, 10),
        (100, 14, -4, 13), (64, 0, -1, 10), (61, -26, 0, 9), (40, -46, 0, 12),
        (0, -46, 0, 14)), bank=1.15, max_bank=20)
    r.pit_lane(4.18, 4.86)
    r.width(3, 3750)
    r.width(10, 3370)
    r.width(17, 3740)
    r.width(19, 4280)
    r.jump('over+1800', 5200, 1800, 180)
    return r.build()


def theed():
    # A high aqueduct splits just before the first cascade. The river then
    # gathers speed through three terraces and empties into the basin.
    r = circuit(0.95, corners(
        (0, 0, 3, 0), (0, 32, 4, 17), (-24, 59, 8, 14), (-16, 87, 9, 10),
        (10, 96, 10, 10), (26, 122, 11, 10), (98, 122, 11, 13),
        (121, 98, 8, 12), (152, 102, 6, 10), (163, 82, 3, 7),
        (143, 62, 0, 11), (154, 36, -4, 13), (134, 15, -7, 11),
        (111, 29, -8, 3.3), (98, 20, -8, 8), (102, -13, -8, 13),
        (132, -46, -4, 14), (116, -72, 0, 9), (94, -68, 2, 4.5),
        (79, -37, 6, 9), (54, -33, 6, 8), (31, -61, 3, 14), (0, -54, 3, 10)),
        bank=.95, max_bank=16)
    r.fork(5.16, 5.84, 8400, lift=2000)
    r.pit_lane(22.16, 22.70)
    r.width(5, 3600)
    r.width(11, 4050)
    r.width(16, 3400)
    return r.build()


def kobe():
    # Hook behind the container terminal. A blind cargo shed feeds into
    # a long, arched bridge, followed by a pair of square quay corners.
    r = circuit(0.89, corners(
        (0, 0, 0, 0), (0, 39, 0, 8), (21, 53, 1, 7), (21, 94, 2, 8),
        (59, 94, 1, 4), (59, 61, 0, 8), (83, 61, 0, 7), (99, 90, 1, 12),
        (120, 90, 1, 7), (146, 59, 0, 12), (180, 59, 0, 8),
        (201, 81, 0, 12), (232, 66, 1, 12), (232, 36, 1, 9),
        (209, 23, 3, 10), (209, -5, 7, 12), (186, -28, 11, 19),
        (106, -28, 5, 10), (106, 4, 1, 3.7), (78, 4, 0, 7), (78, -57, -2, 11),
        (51, -76, -1, 12), (34, -51, 0, 8), (0, -51, 0, 10)), bank=.85)
    r.pit_lane(19.17, 19.82)
    r.height(16.39, 13500)
    r.width(4, 3850)
    r.width(9, 3150)
    r.width(15, 3450)
    r.width(18, 3980)
    # Give the field room to merge out of the pits, squeeze through the
    # warehouse and fan out again before the turn onto the grid.
    r.width(19.39, 3950)
    r.width(21.32, 3480)
    r.width(23, 4250)
    return r.build()


def hekla():
    # The old service road winds up the west face. One committed launch
    # over the fissure followed by a long downhill run with two false flats.
    r = circuit(0.84, corners(
        (0, 0, 0, 0), (0, 30, 1, 10), (-29, 58, 4, 14), (-27, 84, 7, 12),
        (2, 93, 9, 8), (17, 72, 11, 8), (37, 80, 13, 3.6),
        (35, 109, 16, 10), (4, 133, 18, 14), (14, 162, 19, 10),
        (40, 161, 20, 12), (62, 141, 19, 9), (83, 156, 18, 8),
        (104, 145, 17, 10), (160, 145, 15, 15), (180, 115, 9, 9),
        (158, 95, 4, 8), (170, 75, 4, 8), (196, 69, 3, 4.1), (196, 42, -2, 11),
        (157, 27, -5, 13), (144, 3, -5, 9), (159, -23, -2, 7), (135, -41, -2, 10),
        (111, -21, -4, 10), (85, -28, -3, 9), (65, -58, 0, 15), (0, -58, 0, 15)),
        bank=1.25, max_bank=21)
    r.pit_lane(26.15, 26.81)
    r.jump(13.32, 7100, 2100, 235)
    r.width(9, 3650)
    r.width(13.2, 3290)
    r.width(13.6, 4450)
    r.width(15, 3800)
    r.width(21, 3420)
    return r.build()


def bespin():
    # The loop is wrapped around the gas intake. A second pressure line
    # undercuts the high road on the way back out to the city.
    r = circuit(0.74, corners(
        (0, 0, 1, 0), (0, 40, 1, 16), (-22, 64, 4, 9), (-15, 91, 7, 12),
        (16, 104, 9, 10), (38, 86, 12, 9), (58, 93, 13, 8), (58, 121, 14, 11),
        (33, 147, 13, 12), (46, 174, 11, 13), (83, 174, 11, 16),
        helix(128, 152, 22, 0, 450, 11, -12, 'well'),
        (150, 113, -12, 14), (181, 90, -11, 10), (212, 100, -9, 9),
        (223, 71, -8, 10), (190, 47, -3, 9), (202, 19, -1, 10),
        (229, 10, 0, 8), (230, -17, 1, 9), (204, -38, 2, 9), (138, -38, 3, 10),
        (119, -6, 5, 9), (97, -3, 7, 7), (70, -42, 2, 10), (45, -37, 0, 8),
        (22, -65, 1, 9), (0, -53, 1, 9)), bank=1.2, max_bank=19)
    r.pit_lane(.14, .84)
    r.fork(29.12, 29.84, 7600, lift=-2100)
    r.width(6, 3680)
    r.width('well0', 3550)
    r.width('well8', 4100)
    r.width(24, 3620)
    r.width(32, 3900)
    return r.build()
