"""Check built scenery against the driveable space of each road section."""
import numpy as np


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


def intrusions(track):
    """Check the central 90% of the road from 60 to 2250 units above it.
    Approximate each banked section with a single sloping plane. Lights and
    steam can cross the road. Moving models are checked at their rest pose.
    """
    faces = [(m.name, p.points) for m in track.models for p in m.polygons if not p.glow]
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
