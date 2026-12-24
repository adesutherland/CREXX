"""Clearance and contact measurements on the renderer's line and Bézier centrelines."""

from dataclasses import dataclass, field
from itertools import combinations, product
from math import hypot, isfinite, ulp


DISTANCE_MAX_ERROR = 0.02  # World points, including the width-adjusted gap.
CHORD_MAX_ERROR = 0.004
MAX_SUBDIVISIONS = 8
# Keep the numerical margin well above floating-point error even for router
# detours outside the native 100,000,000 pt position bounds.
COORDINATE_LIMIT = 1_000_000_000


def distance_between(a, b):
    return hypot(a[0] - b[0], a[1] - b[1])


def interpolate(start, end, t):
    return tuple(a + t * (b - a) for a, b in zip(start, end))


@dataclass(frozen=True)
class Chord:
    start: tuple
    end: tuple
    before: float
    after: float
    bounds: tuple = field(init=False)

    def __post_init__(self):
        bounds = tuple(tuple(sorted(coordinates)) for coordinates in zip(self.start, self.end))
        object.__setattr__(self, "bounds", bounds)

    def parameter(self, t):
        return self.before + t * (self.after - self.before)


def curve_chords(points, before=0.0, after=1.0, remaining=MAX_SUBDIVISIONS):
    start, first, second, end = points
    # Represent the endpoint chord as a cubic with the same parameter. The
    # convex hull of the two internal control point differences bounds the
    # distance between each chord point and its corresponding Bézier point.
    if (distance_between(first, interpolate(start, end, 1 / 3)) <= CHORD_MAX_ERROR
            and distance_between(second, interpolate(start, end, 2 / 3)) <= CHORD_MAX_ERROR):
        yield Chord(start, end, before, after)
        return
    if remaining == 0:
        raise ValueError("Could not bound the rounded bend's distance within 0.02 pt")
    left, right = split(points, 0.5)
    middle = (before + after) / 2
    yield from curve_chords(left, before, middle, remaining - 1)
    yield from curve_chords(right, middle, after, remaining - 1)


@dataclass(frozen=True)
class Primitive:
    command_index: int
    points: tuple
    _chords: tuple = field(default=None, init=False, repr=False, compare=False)

    @property
    def chords(self):
        if self._chords is None:
            if any(abs(coordinate) > COORDINATE_LIMIT for point in self.points for coordinate in point):
                raise ValueError("Local clearance coordinates exceed the supported numerical range")
            if len(self.points) == 2:
                chords = (Chord(*self.points, 0.0, 1.0),)
            else:
                chords = tuple(curve_chords(self.points))
            object.__setattr__(self, "_chords", chords)
        return self._chords

    def point(self, t):
        if t == 0 or t == 1:
            return self.points[0 if t == 0 else -1]
        points = self.points
        while len(points) > 1:
            points = tuple(interpolate(a, b, t) for a, b in zip(points, points[1:]))
        return points[0]


def project(point, chord):
    dx = chord.end[0] - chord.start[0]
    dy = chord.end[1] - chord.start[1]
    squared_length = dx * dx + dy * dy
    if squared_length == 0:
        return 0.0
    along = (point[0] - chord.start[0]) * dx + (point[1] - chord.start[1]) * dy
    return max(0.0, min(1.0, along / squared_length))


def closest_chord_parameters(a, b):
    ax, ay = (end - start for start, end in zip(a.start, a.end))
    bx, by = (end - start for start, end in zip(b.start, b.end))
    dx, dy = (second - first for first, second in zip(a.start, b.start))
    determinant = ax * by - ay * bx
    if determinant:
        u = (dx * by - dy * bx) / determinant
        v = (dx * ay - dy * ax) / determinant
        if 0 <= u <= 1 and 0 <= v <= 1:
            return u, v
    # In the absence of an interior crossing, one endpoint attains the
    # minimum. This also covers parallel, overlapping and zero-length lines.
    candidates = ((0.0, project(a.start, b)), (1.0, project(a.end, b)),
                  (project(b.start, a), 0.0), (project(b.end, a), 1.0))
    return min(candidates, key=lambda uv: distance_between(interpolate(a.start, a.end, uv[0]),
                                                          interpolate(b.start, b.end, uv[1])))


def nearest_approach(curve, others):
    """Return the other primitive, parameters and points on the original paths.

    The closest chord pair is within two chord errors of the true minimum.
    Evaluating those same parameters on the Béziers adds at most two more,
    giving 0.016 pt plus a rounding margin at native diagram coordinates.
    """
    distance, nearest = float("inf"), None
    chords = curve.chords
    for other in others:
        for a in chords:
            for b in other.chords:
                # A gap on either axis already bounds the chord distance.
                if any(max(p[0] - q[1], q[0] - p[1]) >= distance for p, q in zip(a.bounds, b.bounds)):
                    continue
                u, v = closest_chord_parameters(a, b)
                candidate = distance_between(interpolate(a.start, a.end, u), interpolate(b.start, b.end, v))
                if candidate < distance:
                    distance = candidate
                    nearest = other, a.parameter(u), b.parameter(v)
    if nearest is None:
        raise ValueError("Local clearance needs a candidate path or frame side")
    other, u, v = nearest
    return other, [u, v], [curve.point(u), other.point(v)]


# Contact geometry uses the original controls. A terminal search box is at most
# this wide on either axis. Roots closer than this can remain unresolved.
CONTACT_RESOLUTION = 0.001
CONTACT_ANGLE = 1e-6
LINE_MATCH = 1e-6
COINCIDENCE_FLOOR = 1e-8
LENGTH_ERROR = 0.001
MAX_CONTACT_VISITS = 4096


def contact_tolerances():
    return {"root_box_pt": CONTACT_RESOLUTION, "direction_sine": CONTACT_ANGLE,
            "coordinate_match_min_pt": COINCIDENCE_FLOOR, "coordinate_match_ulps": 32,
            "coordinate_limit_pt": COORDINATE_LIMIT, "straight_match_pt": LINE_MATCH,
            "shared_run_length_error_target_pt": LENGTH_ERROR, "max_curve_box_visits": MAX_CONTACT_VISITS}


def difference(a, b):
    return tuple(x - y for x, y in zip(a, b))


def determinant(a, b):
    return a[0] * b[1] - a[1] * b[0]


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1]


def unit(vector):
    length = hypot(*vector)
    return tuple(value / length for value in vector) if length else (0.0, 0.0)


def control_bounds(points):
    return tuple((min(axis), max(axis)) for axis in zip(*points))


def separated(a, b, margin):
    return any(max(p[0] - q[1], q[0] - p[1]) > margin for p, q in zip(a, b))


def split(points, t):
    left, right = [], []
    while len(points) > 1:
        left.append(points[0])
        right.append(points[-1])
        points = tuple(interpolate(a, b, t) for a, b in zip(points, points[1:]))
    return (*left, points[0]), (points[0], *reversed(right))


def portion(points, lo, hi):
    left, _ = split(points, hi)
    return split(left, lo / hi)[1] if lo else left


def derivative(primitive, t):
    controls = tuple(difference(b, a) for a, b in zip(primitive.points, primitive.points[1:]))
    while len(controls) > 1:
        controls = tuple(interpolate(a, b, t) for a, b in zip(controls, controls[1:]))
    return tuple((len(primitive.points) - 1) * value for value in controls[0])


def scalar_point(controls, t):
    while len(controls) > 1:
        controls = tuple(a + t * (b - a) for a, b in zip(controls, controls[1:]))
    return controls[0]


def scalar_roots(controls, margin):
    """Isolate roots by the derivative roots and monotone intervals of a cubic."""
    if max(controls) - min(controls) <= margin:
        return [0.0, 1.0] if abs(controls[0]) <= margin else []
    turns = scalar_roots(tuple(b - a for a, b in zip(controls, controls[1:])), margin / 8)
    breaks = [0.0, *(t for t in turns if 0 < t < 1), 1.0]
    values = [scalar_point(controls, t) for t in breaks]
    roots = [t for t, value in zip(breaks, values) if abs(value) <= margin]
    for lo, hi, before, after in zip(breaks, breaks[1:], values, values[1:]):
        if not (before < -margin and after > margin or before > margin and after < -margin):
            continue
        for _ in range(53):
            mid = (lo + hi) / 2
            if (scalar_point(controls, mid) < 0) == (before < 0):
                lo = mid
            else:
                hi = mid
        roots.append((lo + hi) / 2)
    return sorted(roots)


def point_parameters(primitive, point, margin):
    bounds = control_bounds(primitive.points)
    axis = max(range(2), key=lambda i: bounds[i][1] - bounds[i][0])
    controls = tuple(p[axis] - point[axis] for p in primitive.points)
    return [t for t in scalar_roots(controls, margin) if distance_between(primitive.point(t), point) <= margin]


def endpoint_matches(a, b, margin):
    ends = [(u, v) for u in (0.0, 1.0) for v in point_parameters(b, a.point(u), margin)]
    ends += [(u, v) for v in (0.0, 1.0) for u in point_parameters(a, b.point(v), margin)
             if (u, v) not in ends]
    return ends


def same_arc(a, b, ends, margin):
    # At least one end of each overlap interval is a command endpoint.
    # Test the controls of the reparameterized pieces between matched ends.
    for first, last in combinations(sorted(ends), 2):
        u, v = first
        uu, vv = last
        if u == uu or v == vv or distance_between(a.point(u), a.point(uu)) <= margin:
            continue
        left, right = portion(a.points, u, uu), portion(b.points, min(v, vv), max(v, vv))
        if v > vv:
            right = right[::-1]
        if all(distance_between(p, q) <= margin for p, q in zip(left, right)):
            return left
    return None


def arc_length(points, width=2 * LENGTH_ERROR, remaining=12):
    # The endpoint chord and control polygon bound the original arc length.
    low = distance_between(points[0], points[-1])
    high = sum(distance_between(a, b) for a, b in zip(points, points[1:]))
    if high - low <= width or remaining == 0:
        return (low + high) / 2, max(0, (high - low) / 2)
    left, right = split(points, 0.5)
    a, ae = arc_length(left, width / 2, remaining - 1)
    b, be = arc_length(right, width / 2, remaining - 1)
    return a + b, ae + be


@dataclass(frozen=True)
class Contact:
    point: tuple
    parameters: tuple


def line_line(a, b, margin):
    av = difference(a.points[-1], a.points[0])
    bv = difference(b.points[-1], b.points[0])
    offset = difference(b.points[0], a.points[0])
    alen, blen = hypot(*av), hypot(*bv)
    denominator = determinant(av, bv)
    if abs(denominator) > CONTACT_ANGLE * alen * blen:
        u, v = determinant(offset, bv) / denominator, determinant(offset, av) / denominator
        if -margin / alen <= u <= 1 + margin / alen and -margin / blen <= v <= 1 + margin / blen:
            return [Contact(a.point(u), (u, v))], None
    elif all(abs(determinant(difference(p, a.points[0]), av)) <= margin * alen for p in b.points):
        axis = int(abs(av[1]) > abs(av[0]))
        (lo, hi), (other_lo, other_hi) = (control_bounds(p.points)[axis] for p in (a, b))
        lo, hi = max(lo, other_lo), min(hi, other_hi)
        if hi - lo > margin:
            return [], tuple(a.point((at - a.points[0][axis]) / av[axis]) for at in (lo, hi))
    return [], None


def line_curve(line, curve, margin, roundoff):
    start, end = line.points
    direction = difference(end, start)
    along = unit(direction)
    controls = tuple(determinant(along, difference(p, start)) for p in curve.points)
    length = hypot(*direction)
    contacts, uncertain = [], False
    for v in scalar_roots(controls, margin):
        point = curve.point(v)
        offset = difference(point, start)
        u = dot(along, offset) / length
        if -margin / length <= u <= 1 + margin / length:
            if abs(scalar_point(controls, v)) <= roundoff:
                contacts.append(Contact(point, (u, v)))
            else:
                uncertain = True
    return contacts, uncertain


@dataclass(frozen=True)
class CurvePiece:
    points: tuple
    lo: float = 0.0
    hi: float = 1.0
    bounds: tuple = field(init=False)
    width: float = field(init=False)

    def __post_init__(self):
        bounds = control_bounds(self.points)
        object.__setattr__(self, "bounds", bounds)
        object.__setattr__(self, "width", max(hi - lo for lo, hi in bounds))

    def halves(self):
        left, right = split(self.points, 0.5)
        mid = (self.lo + self.hi) / 2
        return CurvePiece(left, self.lo, mid), CurvePiece(right, mid, self.hi)


def hull_separates(a, b, margin):
    # Project onto control polygon normals as a tighter test than axis bounds.
    for points in (a.points, b.points):
        for start, end in zip(points, points[1:] + points[:1]):
            direction = unit(difference(end, start))
            p, q = (tuple(determinant(direction, difference(pt, start)) for pt in piece.points)
                    for piece in (a, b))
            if max(min(p) - max(q), min(q) - max(p)) > margin:
                return True
    return False


def refine_root(a, b, left, right, margin):
    u, v = (left.lo + left.hi) / 2, (right.lo + right.hi) / 2
    a_span, b_span = left.hi - left.lo, right.hi - right.lo
    for _ in range(30):
        p, q = a.point(u), b.point(v)
        av, bv = derivative(a, u), derivative(b, v)
        det = determinant(av, bv)
        if not det or p == q:
            break
        offset = difference(q, p)
        uu, vv = u + determinant(offset, bv) / det, v + determinant(offset, av) / det
        # The search box may border a root on its boundary. Leave space for
        # that root, while excluding convergence to a distant intersection.
        if not (left.lo - a_span <= uu <= left.hi + a_span
                and right.lo - b_span <= vv <= right.hi + b_span
                and -a_span <= uu <= 1 + a_span and -b_span <= vv <= 1 + b_span):
            break
        u, v = max(0, min(1, uu)), max(0, min(1, vv))
    p, q = a.point(u), b.point(v)
    if distance_between(p, q) <= margin:
        return Contact(interpolate(p, q, 0.5), (u, v))
    return None


def crossing_witness(a, b, root, margin):
    """Bracket a root by the actual curves' reversed order on a common axis."""
    u, v = root.parameters
    av, bv = derivative(a, u), derivative(b, v)
    au, bu = unit(av), unit(bv)
    sign = 1 if dot(au, bu) >= 0 else -1
    axis = unit(tuple(x + sign * y for x, y in zip(au, bu)))
    for radius in (CONTACT_RESOLUTION, CONTACT_RESOLUTION / 4, CONTACT_RESOLUTION / 16):
        sections = []
        for curve, t, tangent in ((a, u, av), (b, v, bv)):
            along = abs(dot(axis, tangent))
            if not along:
                break
            span = radius / along
            points = portion(curve.points, max(0, t - span), min(1, t + span))
            projected = tuple(dot(axis, difference(p, root.point)) for p in points)
            if projected[0] > projected[-1]:
                projected, points = projected[::-1], points[::-1]
            if projected != tuple(sorted(projected)):
                break
            sections.append((Primitive(curve.command_index, points), projected))
        if len(sections) != 2:
            continue
        low = max(projected[0] for _, projected in sections)
        high = min(projected[-1] for _, projected in sections)
        if not low < -margin or not high > margin:
            continue
        signs = []
        for station in (low, high):
            samples = []
            for curve, projected in sections:
                roots = scalar_roots(tuple(value - station for value in projected), margin / 16)
                if len(roots) == 1:
                    samples.append(curve.point(roots[0]))
            if len(samples) == 2:
                signs.append(determinant(axis, difference(*samples)))
        if len(signs) == 2 and min(signs) < -margin and max(signs) > margin:
            return True
    return False


def curve_curve(a, b, ends, margin, roundoff):
    # Discard disjoint control hulls and refine only small surviving regions.
    # Keep unresolved boxes as uncertainty unless they adjoin a resolved contact.
    stack = [(CurvePiece(a.points), CurvePiece(b.points))]
    contacts = [Contact(interpolate(a.point(u), b.point(v), 0.5), (u, v)) for u, v in ends
                if distance_between(a.point(u), b.point(v)) <= roundoff]
    touches, unresolved = [], []
    for _ in range(MAX_CONTACT_VISITS):
        if not stack:
            break
        left, right = stack.pop()
        if separated(left.bounds, right.bounds, margin) or hull_separates(left, right, margin):
            continue
        if max(left.width, right.width) <= CONTACT_RESOLUTION:
            root = refine_root(a, b, left, right, margin)
            if root:
                u, v = root.parameters
                angle = abs(determinant(unit(derivative(a, u)), unit(derivative(b, v))))
                if angle > CONTACT_ANGLE:
                    if crossing_witness(a, b, root, margin):
                        contacts.append(root)
                        continue
                elif distance_between(a.point(u), b.point(v)) <= roundoff:
                    touches.append(root)
                    continue
            unresolved.append(left.bounds)
            continue
        if left.width >= right.width:
            stack.extend((half, right) for half in left.halves())
        else:
            stack.extend((left, half) for half in right.halves())
    uncertain = bool(stack) or any(
        all(separated(box, control_bounds((root.point,)), CONTACT_RESOLUTION) for root in (*contacts, *touches))
        for box in unresolved)
    return contacts, uncertain


def endpoint_arm(primitive, t, increasing, margin):
    # At a repeated endpoint control, the first nonzero control difference
    # determines the direction. Within a command use its actual derivative.
    if (t == 0 and increasing) or (t == 1 and not increasing):
        points = primitive.points if increasing else primitive.points[::-1]
        return next((unit(difference(p, points[0])) for p in points[1:]
                     if distance_between(p, points[0]) > margin), (0.0, 0.0))
    tangent = unit(derivative(primitive, t))
    return tangent if increasing else tuple(-value for value in tangent)


def incident_arms(route, index, t, point, margin):
    primitive = route[index]
    if distance_between(point, primitive.points[0]) <= margin:
        if index == 0:
            return None
        return endpoint_arm(route[index - 1], 1, False, margin), endpoint_arm(primitive, 0, True, margin)
    if distance_between(point, primitive.points[-1]) <= margin:
        if index == len(route) - 1:
            return None
        return endpoint_arm(primitive, 1, False, margin), endpoint_arm(route[index + 1], 0, True, margin)
    return endpoint_arm(primitive, t, False, margin), endpoint_arm(primitive, t, True, margin)


def transverse_contact(root, a, b, i, j, margin):
    u, v = root.parameters
    left = incident_arms(a, i, u, root.point, margin)
    right = incident_arms(b, j, v, root.point, margin)
    if left is None or right is None:
        return False
    # A proper route crossing has four alternating rays about the point.
    # Test that each route's unit chord strictly separates the other rays.
    def apart(arms, others):
        direction = unit(difference(arms[1], arms[0]))
        signed = sorted(determinant(direction, difference(end, arms[0])) for end in others)
        return signed[0] < -CONTACT_ANGLE and signed[1] > CONTACT_ANGLE
    return apart(left, right) and apart(right, left)


def contact_primitives(primitives, margin):
    result = []
    for primitive in primitives:
        start, end = primitive.points[0], primitive.points[-1]
        along = unit(difference(end, start))
        if not any(distance_between(start, p) > margin for p in primitive.points[1:]):
            continue
        if len(primitive.points) == 4 and start != end:
            offsets = tuple(difference(p, start) for p in primitive.points)
            positions = [sum(x * y for x, y in zip(along, p)) for p in offsets]
            if (positions == sorted(positions)
                    and all(abs(determinant(along, p)) <= margin for p in offsets)):
                primitive = Primitive(primitive.command_index, (start, end))
        result.append(primitive)
    return result


def path_contacts(first, second):
    """Return proper crossings, coincident command intervals and uncertainty."""
    coordinates = (abs(coordinate) for item in (*first, *second) for p in item.points for coordinate in p)
    largest = max(coordinates, default=0.0)
    if not isfinite(largest) or largest > COORDINATE_LIMIT:
        return [], [], True
    roundoff = max(1e-14, 8 * ulp(largest))
    margin = max(COINCIDENCE_FLOOR, 32 * ulp(largest))
    straight_margin = max(LINE_MATCH, margin)
    origin = first[0].points[0] if first else (0.0, 0.0)

    def local(primitives):
        return contact_primitives(
            [Primitive(item.command_index, tuple(difference(p, origin) for p in item.points)) for item in primitives],
            margin,
        )

    def world(point):
        return tuple(a + b for a, b in zip(origin, point))

    a, b = local(first), local(second)
    crossings, shared, uncertain = [], [], False
    for (i, left), (j, right) in product(enumerate(a), enumerate(b)):
        straight = len(left.points) == len(right.points) == 2
        if separated(control_bounds(left.points), control_bounds(right.points), straight_margin if straight else margin):
            continue
        commands = [left.command_index, right.command_index]
        if straight:
            roots, run = line_line(left, right, straight_margin)
        elif len(left.points) == len(right.points) == 4:
            ends = endpoint_matches(left, right, margin)
            run = same_arc(left, right, ends, margin)
            if run is None:
                roots, missing = curve_curve(left, right, ends, margin, roundoff)
                uncertain |= missing
        else:
            run = None
            if len(left.points) == 2:
                roots, missing = line_curve(left, right, margin, roundoff)
            else:
                contacts, missing = line_curve(right, left, margin, roundoff)
                roots = [Contact(root.point, root.parameters[::-1]) for root in contacts]
            uncertain |= missing
        if run is not None:
            length, error = arc_length(tuple(difference(point, run[0]) for point in run))
            if len(run) == 4:
                # Include matching and subdivision roundoff in the interval.
                error += 4 * margin
            detail = {"from_pt": run[0], "to_pt": run[-1], "command_indices": commands, "length_pt": length}
            if error:
                detail["length_error_pt"] = error
            shared.append(detail)
            continue
        for root in roots:
            if not transverse_contact(root, a, b, i, j, max(2 * margin, LINE_MATCH)):
                continue
            nearest = min((distance_between(root.point, item["point"]) for item in crossings), default=float("inf"))
            if nearest <= max(2 * margin, LINE_MATCH):
                continue
            if not straight and nearest < CONTACT_RESOLUTION:
                uncertain = True
                continue
            crossings.append({"point": root.point, "command_indices": commands})
    for crossing in crossings:
        crossing["point"] = world(crossing["point"])
    for run in shared:
        run["from_pt"], run["to_pt"] = world(run["from_pt"]), world(run["to_pt"])
    return crossings, shared, uncertain
