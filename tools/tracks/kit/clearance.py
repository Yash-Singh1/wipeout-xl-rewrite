"""Check built scenery against the driveable space of each road section."""
import numpy as np

from .mesh import Model


def clip(points, axis, sign, limit):
    """Clip a polygon to one side of a plane, keeping edge intersections."""
    out = []
    a = points[-1]
    for b in points:
        da, db = (a[axis]-limit)*sign, (b[axis]-limit)*sign
        if da*db < 0:
            out.append(a + (b-a)*(da/(da-db)))
        if db <= 0:
            out.append(b)
        a = b
    return out


def poses(motion, pivot):
    """Sample spin angles and the same uneven Hermite curves as FollowKeys."""
    if motion['kind'] == 1:
        for i in range(12):
            angles = [0, 0, 0]
            angles[(1, 0, 2)[motion['a']]] = i*30 + motion['c']*360/4096
            yield 'spin%d' % i, pivot, angles
        return
    keys = np.asarray(motion['keys'], float)
    for i, start in enumerate(keys):
        if not start[7]:
            continue
        end = keys[min(i+1, len(keys)-1)]
        span = end[0] - start[0]
        count = max(1, min(8, int(np.ceil(span/12))))
        for step in range(count):
            u = step/count
            if step and motion['a']:
                prev, after = keys[max(0, i-1)], keys[min(i+2, len(keys)-1)]
                a = (end-prev)*span/(end[0]-prev[0])
                b = (after-start)*span/(after[0]-start[0])
                key = start + (end-start)*u*u*(3-2*u) + u*(1-u)*((1-u)*a-u*b)
            else:
                key = start + (end-start)*u
            yield 'frame%.1f' % key[0], key[1:4]*[1, -1, 1], key[4:7]*360/4096


def solid_faces(track):
    moving = {m['name']: m for m in track.motion.items if m['kind'] in (1, 2)}
    for model in track.models:
        faces = [p.points for p in model.polygons if not p.glow]
        if not faces:
            continue
        for points in faces:
            yield model.name, points
        if model.name in moving:
            pivot = model.pivot
            if pivot is None:
                vertices = np.vstack(faces)
                pivot = np.round((vertices.min(0)+vertices.max(0))/2)
            local = np.array([p + [p[-1]]*(4-len(p)) for p in faces]) - pivot
            for label, pos, (heading, pitch, roll) in poses(moving[model.name], pivot):
                matrix = Model('pose').move(pos, heading, pitch=pitch, roll=roll).matrix
                for original, points in zip(faces, local @ matrix.T + pos):
                    yield model.name + '/' + label, list(points[:len(original)])


def intrusions(track):
    """Check the central 90% of the road from 60 to 2250 units above it.
    Approximate each banked section with a single sloping plane. Lights and
    steam can cross the road. Moving models are sampled along their paths.
    """
    faces = list(solid_faces(track))
    if not faces:
        return
    vertices = np.array([points + [points[-1]]*(4-len(points)) for _, points in faces])
    lo, hi = vertices.min(1), vertices.max(1)
    low, high = np.array([-.9, -.94, 60]), np.array([.9, .94, 2250])
    for i, sec in enumerate(track.road.sections):
        # Work in half widths, half lengths and units of height above the road.
        across = (sec.back.right + sec.front.right)/2 - sec.centre
        along = sec.front.mid - sec.centre
        up = (sec.back.up + sec.front.up)/2
        axes = np.array([across, along, up])
        centre = sec.centre + ((low+high)/2) @ axes
        reach = ((high-low)/2) @ np.abs(axes)
        near = np.nonzero(((lo <= centre+reach) & (hi >= centre-reach)).all(1))[0]
        if not len(near):
            continue
        local = (vertices[near]-sec.centre) @ np.linalg.inv(axes)
        inside = ((local.min(1) <= high) & (local.max(1) >= low)).all(1)
        seen = set()
        for k in np.nonzero(inside)[0]:
            name, points = faces[near[k]]
            if name in seen:
                continue
            polygon = list(local[k, :len(points)])
            for axis in range(3):
                polygon = clip(polygon, axis, 1, high[axis])
                if polygon:
                    polygon = clip(polygon, axis, -1, low[axis])
                if not polygon:
                    break
            if polygon:
                seen.add(name)
                yield '%s intersects section %d at %.2f' % (name, i, sec.place)
