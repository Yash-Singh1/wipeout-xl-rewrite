"""Course plans in thousands of game units. A numbered bend also locates its art and racing line."""
import numpy as np
from kit import Road, corners, helix, unit
from kit.layout import Line


def circuit(scale, plan, **options):
    # Keep lane width and jump length in ship units while adjusting lap time.
    return Road([c._replace(x=c.x*scale, z=c.z*scale, r=c.r*scale) for c in plan], **options)


def karman():
    # Eastbound under the transfer, westbound through the catch tower,
    # then south over the transfer and back above the landing deck.
    r = circuit(.84, corners(
        (0, 10, 0, 0, 'grid'), (0, 33, 4.2, 17), (16, 53, -6, 12), (14, 72, -9, 10),
        (30, 88, -6, 13), (88, 88, -6, 12, 'under'), (120, 88, -4, 12),
        (145, 109, 1, 10), (165, 102, 4, 7), (182, 112, 5, 9), (215, 168, 7, 15),
        (180, 168, 8, 14), (150, 168, 8, 0), (125, 168, 8, 0),
        (100, 168, 8, 0), (61, 168, 8, 14), (59, 147, 6, 11), (88, 132, 6, 12),
        (88, 88, 5, 0, 'over'), (88, 60, 1, 14), (132, 42, -6, 12),
        (132, 16, -2, 11), (109, 16, 4, 11), (109, 65, 12, 10),
        (62, 65, 13, 14), (62, 19, 2, 15), (46, -55, -2, 21), (0, -61, 0, 14)),
        bank=1.15, max_bank=20)
    r.pit_lane(4.28, 4.91, offset=6600)
    # Roll down the deployed solar wing. The compression widens out
    # before the right-hander that points back towards the pits.
    r.width(1.26, 3580)
    r.width(2.35, 4700)
    r.width(3, 3750)
    r.banked(1, 19)
    r.banked(2.06, -27)
    r.banked(3, 25)
    r.width(9, 3900)
    r.width(10, 3760)
    r.width(11, 3900)
    r.width(12, 3500)
    r.width(14, 3500)
    r.width(15, 4000)
    r.fork(11.42, 14.49)
    r.width(17, 3740)
    # Roll off one wall of the bearing onto the other, then straighten
    # for the launch. Both ends of the transfer stay level in roll.
    for at, roll in [(16.6, 12), (17.03, 34), (17.45, -38), (17.8, 0)]:
        r.banked(at, roll)
    r.height(17.51, 9800)
    r.jump('over-2900', 8700, 2850, 295)
    # Flare out onto the recovery deck, then peel away underneath the
    # return span. Climb the inside of the turn in one continuous pull.
    for at, width in [(17.84, 3250), (18.21, 6800), (18.46, 6800), (18.86, 3340),
                      (20, 3780), (21.5, 4480), (22.8, 3690), (24, 3820), (26, 3500)]:
        r.width(at, width)
    for at, bank in [(20.8, 22), (21.18, 38), (21.55, 47), (21.9, 42), (22.24, 24),
                     (22.66, 0), (23, -25)]:
        r.banked(at, bank)
    r.build()
    _service_loop(r)
    _catch_arms(r)
    return r


def _service_loop(r, width=3600, drift=480):
    """Let the ship line up for the pits before the divider, then
    give it a full-width exit lane that tapers back into the straight."""
    a, b = r.pits
    pit = next(lane for lane in r.lanes if lane['red'])
    path = pit['sections']
    road = r.sections

    # Leave room for the outward drift from the preceding right-hander.
    # Set the nose a little farther left, fading back to the racing
    # width before the repair strip.
    for k in range(-1, 5):
        i = a+2+k
        line = road[i].back
        extra = drift * (.5 if k < 0 else .5+.5*np.cos(np.pi*k/5))
        left = line.left - line.out*extra
        road[i-1].front = road[i].back = Line(left, (left+line.right)/2, line.right, line.up)

    # Widen only the port shoulder. The two diagonal edges at each
    # junction are shared by the main road and the end of the pit lane.
    for i, step, run in [(a, 1, 8), (b+2, -1, 9)]:
        for k in range(1-run, 2):
            j = i+step*k
            line = road[j].back
            f = .5+.5*np.cos(np.pi*k/run) if k < 0 else 1-k/2
            left = line.left - line.out * (width*f)
            road[j-1].front = road[j].back = Line(left, (left+line.right)/2, line.right, line.up)
        edge = Line(*(road[i+step*k].back.left for k in range(3)), road[i].back.up)
        if step == 1:
            path[0].back = edge
        else:
            path[-1].front = edge

    # Bow out into space between the two noses. The lane runs parallel
    # to the straight at both ends so the pilot can merge on thrust.
    start, end = road[a+2].back, road[b].back
    spread = pit['offset'] - np.linalg.norm(start.mid-start.left) - width/2
    across = start.out * (width/2)
    for k in range(1, len(path)):
        u = k/len(path)
        inner = (1-u)*start.left + u*end.left - start.out*spread*np.sin(np.pi*u)**2
        path[k-1].front = path[k].back = Line(inner-2*across, inner-across, inner, start.up)


def _catch_arms(r):
    """Braid two traversable routes round the suspended stage. Keep XL's
    actual junctions intact at both ends, including the shared edges."""
    lane = r.lanes[-1]
    branch = lane['sections']
    a, b = r.index(lane['start']), r.index(lane['end'])
    road = r.sections
    up = np.array([0., 1., 0.])
    right = np.array([0., 0., 1.])

    def join(i, line):
        road[i-1].front = road[i].back = line

    # Open a full lane on either side of the incoming centreline. The
    # two open left edges run diagonally from the shoulder to the nose
    # of the divider. XL uses those edges as the low arm's first row.
    for i, step in [(a, 1), (b+2, -1)]:
        for k in range(7):
            line = road[i-step*k].back
            f = .5 + .5*np.cos(np.pi*k/7)
            join(i-step*k, Line(line.left*(1-f)+(line.mid-3600*right)*f,
                                line.mid, line.right*(1-f)+(line.mid+3600*right)*f,
                                unit(line.up*(1-f)+up*f)))
        for k in (1, 2):
            mid = road[i+step*k].back.mid
            join(i+step*k, Line(mid-(2-k)*1800*right, mid+k*900*right,
                                mid+3600*right, up))

    # Match both decks in plan at their tips. Leave a short straight
    # before either bank rolls in, then exchange heights twice.
    start, end = road[a+2].back.mid-1800*right, road[b].back.mid-1800*right
    for path, side in [(road[a+2:b], 1), (branch, -1)]:
        count = len(path)
        t = np.linspace(0, 1, count+1)
        blend = np.sin(np.pi*t)**4
        rise = np.sin(2*np.pi*t)*np.sin(np.pi*t)**1.2
        mids = start+(end-start)*t[:, None]
        spread = 1800+3500*np.sin(np.pi*t)**2-11300*blend
        mids += side*(spread[:, None]*right+5600*rise[:, None]*up)
        for i in range(1, count):
            forward = unit(mids[i+1]-mids[i-1])
            out = unit(np.cross(up, forward))
            lean = np.radians(side*20*np.cos(4*np.pi*t[i])*np.sin(np.pi*t[i])**2)
            out = out*np.cos(lean)-np.cross(forward, out)*np.sin(lean)
            half = 1740 + (130 if side == -1 else 380)*blend[i]
            # At Rapier speed a ship floats over the crest. Give the
            # downhill runout room before the next bank.
            landing = .73 if side == 1 else .44
            shoulder = 1040*np.cos(np.pi/2*min(abs(t[i]-landing)/.20, 1))**2
            edge = out*(half+shoulder)
            line = Line(mids[i]-edge, mids[i], mids[i]+edge, np.cross(forward, out))
            path[i-1].front = path[i].back = line
    for sec, i, step in [(branch[0], a, 1), (branch[-1], b+2, -1)]:
        edge = Line(*(road[i+step*k].back.left for k in range(3)), up)
        if step == 1:
            sec.back = edge
        else:
            sec.front = edge


def _viaduct(r):
    """Fork on a straight. The two open road edges are also the exact
    diagonal across the first (or last) section of the left-hand route."""
    lane = r.lanes[0]
    a, b = r.index(lane['start']), r.index(lane['end'])
    road, branch = r.sections, lane['sections']
    up = np.array([0., 1., 0.])
    right = unit(np.cross(up, road[b].back.mid-road[a+2].back.mid))
    centres = np.array([sec.back.mid for sec in road[a+2:b+1]])
    # Level the shared rows, then spread the change in grade over the
    # full span. This keeps the diagonal planar without a kick at its lip.
    heights = [road[i].back.mid[1] for i in (a, b+2)]
    depth = centres[len(centres)//2, 1] - np.mean(heights)

    def join(path, i, line):
        path[i-1].front = path[i].back = line

    # Open by half a lane over the approach. Bias the point slightly
    # left so a ship on the centreline can continue under the arches.
    exit_drift = 730 if lane['lift'] < 0 else 0
    for (i, step), height in zip([(a, 1), (b+2, -1)], heights):
        for k in range(-5, 3):
            j = i+step*k
            line = road[j].back
            weight = .5+.5*np.cos(np.pi*min(k, 0)/6)
            width = 3200 + (exit_drift if step < 0 else 0)
            left = line.mid - right*(width - (width-500)*max(k, 0)/2)
            outer = line.mid + right*2560
            left = line.left*(1-weight)+left*weight
            outer = line.right*(1-weight)+outer*weight
            if k >= 0:
                left[1] = outer[1] = height
            join(road, j, Line(left, (left+outer)/2, outer, unit(line.up*(1-weight)+up*weight)))
        edge = Line(*(road[i+step*k].back.left for k in range(3)), up)
        if step == 1:
            branch[0].back = edge
        else:
            branch[-1].front = edge

    # Give the short pressure line the entire half-span to turn back.
    # The aqueduct needs to clear its stone piers a little earlier.
    bend, lead = (.38, 1340) if lane['lift'] > 0 else (.5, 3750)
    # The fork's two tips share a low, vertical seam. The walls grow
    # to full height only after the decks have cleared one another.
    for path, side in [(road[a+2:b], 1), (branch, -1)]:
        for k in range(1, len(path)):
            t = k/len(path)
            u = min(t, 1-t)
            pos = t*(len(centres)-1)
            i = int(pos)
            mid = centres[i]+(centres[i+1]-centres[i])*(pos-i)
            spread = .5-.5*np.cos(np.pi*min(u/bend, 1))
            flare = .5-.5*np.cos(np.pi*min(u/.24, 1))
            bow = np.sin(np.pi*t)
            mid[1] = heights[0]*(1-t) + heights[1]*t + depth*bow**2
            out, normal = right, up
            if side > 0:
                mid = mid + right*1030*(1-flare)
                half = 1530+240*flare
            else:
                mid = mid - right*(1850+lead*bow+(lane['offset']-1850-lead)*spread)
                mid += up*lane['lift']*bow**2
                half = 1350+440*flare
                if lane['lift'] < 0:
                    # Keep the inside edge against the pipes, with a
                    # little extra room for drift on the way back up.
                    shoulder = .5*exit_drift*np.sin(np.pi/2*np.clip((t-.6)/.25, 0, 1))**2
                    mid = mid - right*shoulder
                    half += shoulder
                    # Bank into the fast right-hander under the ducts,
                    # unwinding before the shared row.
                    lean = np.radians(35)*np.cos(np.pi/2*min(1, abs(t-.57)/.36))**2
                    out = right*np.cos(lean) - up*np.sin(lean)
                    normal = up*np.cos(lean) + right*np.sin(lean)
            join(path, k, Line(mid-half*out, mid, mid+half*out, normal))
        _taper_rail(path, -side)
    return r


def _taper_rail(path, side):
    for line in (path[0].back, path[-1].front):
        line.wall_scale[side] = (0, .09)
    for line in (path[1].back, path[-1].back):
        line.wall_scale[side] = (.45, .55)


def _pit_detour(r, drift=0):
    # Open a full repair lane before the split and taper both sides of
    # the divider so the rails meet at the tips without a vertical lip.
    _service_loop(r, width=3400, drift=drift)
    a, b = r.pits
    _taper_rail(r.sections[a+2:b], -1)
    path = next(lane['sections'] for lane in r.lanes if lane['red'])
    # On a grade the two ends of the diagonal have different normals.
    # Match the divider's normal at the shared rail tip.
    path[0].back.up = r.sections[a+2].back.up
    path[-1].front.up = r.sections[b].back.up
    _taper_rail(path, 1)
    return r


def theed():
    # A high aqueduct splits just before the first cascade. The river then
    # gathers speed through three terraces and empties into the basin.
    r = circuit(0.95, corners(
        (0, 12, 3, 0), (0, 34, 4, 17), (-24, 59, 8, 14), (-16, 87, 9, 10),
        (10, 96, 10, 10), (26, 122, 11, 10), (98, 122, 11, 13),
        (121, 98, 8, 12), (152, 102, 6, 10), (163, 82, 3, 7),
        (137, 62, 0, 8), (154, 36, -4, 10), (134, 15, -7, 11),
        (111, 29, -8, 3.3), (98, 20, -8, 8), (102, -13, -8, 13),
        (132, -46, -4, 14), (116, -72, 0, 9), (94, -68, 2, 4.5),
        (79, -37, 6, 9), (54, -33, 6, 8), (32, -76, 3, 14), (0, -76, 3, 10)),
        bank=.95, max_bank=16)
    # Split before the weir. The low line ducks through the stonework,
    # the outside line climbs above the water and banks back to the merge.
    r.height(5.48, 6850)
    r.fork(5.12, 5.87, 10100, lift=8500, arch=True)
    r.pit_lane(22.21, 22.51, offset=5900)
    r.width(5, 3600)
    # The spillway falls away to the right, then reverses under the
    # arches. Leave room to brake before the blind left at the bottom.
    r.height(9.36, 3300)
    r.height(10.46, -3740)
    r.banked(9.26, 18)
    r.banked(10.06, -17)
    r.width(9.3, 3060)
    r.width(10.5, 3450)
    r.width(11, 4050)
    r.width(16, 3400)
    _viaduct(r.build())
    return _pit_detour(r, drift=480)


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
    r.pit_lane(19.24, 19.76, offset=6100)
    # Two displaced spans of the bridge. Deflect only the straight
    # between the towers, joining at zero slope and curvature.
    u = np.clip((np.arange(r.count)*r.scale-r.s(16.1))/(r.s(16.9)-r.s(16.1)), 0, 1)
    r.line[:, 1] += 9120*np.sin(np.pi*u)**2*np.sin(2*np.pi*u)
    r.height(16.33, 14200)
    r.height(16.76, 6800)
    r.banked(16.31, -14)
    r.banked(16.68, 17)
    r.width(16.27, 3690)
    r.width(16.5, 3010)
    r.width(16.78, 3730)
    r.width(4, 3850)
    r.width(9, 3150)
    r.width(15, 3450)
    r.width(18, 3980)
    # Give the field room to merge out of the pits, squeeze through the
    # warehouse and fan out again before the turn onto the grid.
    r.width(19.39, 3950)
    r.width(21.32, 3480)
    r.width(23, 4250)
    return _pit_detour(r.build())


def hekla():
    # The old service road winds up the west face. Two quick launches
    # over the fissure followed by a long downhill run with two false flats.
    r = circuit(0.84, corners(
        (0, 0, 0, 0), (0, 30, 1, 10), (-29, 58, 4, 14), (-27, 84, 7, 12),
        (2, 93, 9, 8), (17, 72, 11, 8), (37, 80, 13, 3.6),
        (35, 109, 16, 10), (4, 133, 18, 14), (14, 162, 19, 10),
        (40, 161, 20, 12), (62, 141, 19, 9), (83, 156, 18, 8),
        (104, 145, 17, 10), (160, 145, 15, 15), (180, 115, 9, 9),
        (154, 95, 4, 7), (170, 75, 4, 7), (196, 69, 3, 4.1), (196, 42, -2, 11),
        (157, 27, -5, 13), (144, 3, -5, 9), (159, -23, -2, 7), (135, -41, -2, 10),
        (111, -21, -4, 10), (85, -28, -3, 9), (65, -58, 0, 15), (0, -58, 0, 15)),
        bank=1.25, max_bank=21)
    r.pit_lane(26.27, 26.74, offset=6300)
    # Two shelves of the fault. The first landing is also the run-up
    # for the second jump, with a bank change between the two lips.
    r.jump(13.21, 5400, 1900, 235)
    r.height(13.5, 15100)
    r.jump(13.69, 6400, 2360, 240)
    r.banked(13.44, 11)
    r.banked(13.62, -9)
    r.width(9, 3650)
    r.width(13.2, 3290)
    r.width(13.38, 4300)
    r.width(13.65, 3470)
    r.width(13.88, 4650)
    # Off the landing shelf, brake across the camber into a downhill
    # double apex. The saddle crests just before the direction change.
    r.height(15.5, 5160)
    r.height(16.66, 6190)
    r.height(17.57, 2070)
    r.banked(16, -22)
    r.banked(17, 18)
    r.width(15, 3800)
    r.width(16.58, 3110)
    r.width(17.91, 3980)
    r.width(21, 3420)
    _pit_detour(r.build())
    # The basalt rails flare outward more than the other tracks' rails.
    # Keep the divider upright until the two decks have separated.
    a, b = r.pits
    for path, side in [(r.sections[a+2:b], -1), (r.lanes[0]['sections'], 1)]:
        for i in (1, -1):
            path[i].back.wall_scale[side] = (.15, .55)
            path[2*i].back.wall_scale[side] = (.65, 1)
    return r


def bespin():
    # The loop is wrapped around the gas intake. A second pressure line
    # undercuts the high road on the way back out to the city.
    r = circuit(0.74, corners(
        (0, 0, 1, 0), (0, 60, 1, 16), (-21, 73, 4, 9), (-15, 91, 7, 12),
        (16, 104, 9, 10), (38, 86, 12, 9), (58, 93, 13, 8), (58, 121, 14, 11),
        (33, 147, 13, 12), (46, 174, 11, 13), (83, 174, 11, 16),
        [c._replace(x=128000+(c.x-128000)*f, z=152000+(c.z-152000)*f, r=c.r*.78)
         for c, f in zip(helix(128, 152, 22, 0, 450, 11, -12, 'well'), np.linspace(1.34, .86, 10))],
        (147, 113, -12, 14), (181, 90, -11, 10), (212, 100, -9, 9),
        (223, 71, -8, 10), (190, 47, -3, 9), (202, 19, -1, 10),
        (229, 10, 0, 8), (230, -17, 1, 9), (204, -38, 2, 9), (138, -38, 3, 10),
        (119, -6, 5, 9), (97, -3, 7, 7), (70, -42, 2, 10), (45, -37, 0, 8),
        (22, -65, 1, 9), (0, -53, 1, 9)), bank=1.2, max_bank=19)
    r.width(1.05, 3610)
    # The dive tightens towards the shaft. The banking builds in two
    # stages, releasing as the road shoots out below the entry.
    for j in range(10):
        r.banked(11+j, [8, 17, 27, 36, 39, 24, 16, 29, 21, 6][j])
    r.width(14.5, 4350)
    r.width(16.5, 3120)
    r.width(17.9, 3620)
    # A pressure trough on the low line, then a climb to rejoin.
    r.height(29.49, 4920)
    r.fork(29.12, 29.84, 6900, lift=-3200, arch=True)
    r.width(6, 3680)
    r.width('well0', 3550)
    r.width('well8', 4100)
    r.width(24, 3620)
    r.width(32, 3900)
    # Leave the start gantry clear and merge before the first bend.
    r.pit_lane(.32, .68, offset=5650)
    return _pit_detour(_viaduct(r.build()))
