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
        middle = sec.centre
        if hasattr(sec, 'walls'):
            # The disc's own sections are uneven: fit the box inside the road's corners and under its roof.
            back, front = (sec.back.left+sec.back.right)/2, (sec.front.left+sec.front.right)/2
            middle, along = (back+front)/2, (front-back)/2
            across = (sec.back.right-sec.back.left+sec.front.right-sec.front.left)/4
            local = (np.array([sec.back.left, sec.back.right, sec.front.left, sec.front.right])-middle) @ np.linalg.inv([across, along, up])
            across, along = across*np.abs(local[:, 0]).min(), along*np.abs(local[:, 1]).min()
            high = np.array([.9, .94, min(2250, sec.headroom-150) if sec.roof else 2250.])
        axes = np.array([across, along, up])
        centre = middle + ((low+high)/2) @ axes
        reach = ((high-low)/2) @ np.abs(axes)
        near = np.nonzero(((lo <= centre+reach) & (hi >= centre-reach)).all(1))[0]
        if not len(near):
            continue
        local = (vertices[near]-middle) @ np.linalg.inv(axes)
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


def coplanar_overlaps(track):
    """Find overlapping, same-facing opaque polygons within each model.
    Work before PRM rounding, which can turn a shared plane into two
    almost coincident planes. Opposite-facing internal caps are harmless.
    """
    def separated(a, b):
        # A separating edge on either convex face rules out an overlap.
        # Leave two world units for integer rounding at a shared seam.
        for x, y in np.diff(np.vstack([a, a[0]]), axis=0):
            length = np.hypot(x, y)
            if length < 1:
                continue
            axis = np.array([-y, x]) / length
            u, v = a @ axis, b @ axis
            if min(u.max(), v.max()) - max(u.min(), v.min()) <= 2:
                return True
        return False

    for model in track.models:
        planes = {}
        for index, face in enumerate(model.polygons):
            if face.glow:
                continue
            points = np.asarray(face.points)
            normal = np.cross(points[1]-points[0], points[2]-points[0])
            length = np.linalg.norm(normal)
            if length < 1:
                continue
            normal = normal / length
            distance = points @ normal
            if np.ptp(distance) > 1:
                continue
            key = (*np.rint(normal*10000), round(distance[0]))
            flat = np.delete(points, np.argmax(abs(normal)), axis=1)
            lo, hi = flat.min(0), flat.max(0)
            others = planes.setdefault(key, [])
            for j, other, low, high in others:
                if (np.minimum(hi, high) - np.maximum(lo, low) <= 2).any():
                    continue
                if not separated(flat, other) and not separated(other, flat):
                    yield '%s: faces %d and %d overlap on the same plane' % (model.name, j, index)
            others.append((index, flat, lo, hi))
