"""Bounded nearest approaches on the renderer's line and Bézier centrelines."""

from dataclasses import dataclass, field
from math import hypot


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
    a = interpolate(start, first, 0.5)
    b = interpolate(first, second, 0.5)
    c = interpolate(second, end, 0.5)
    d = interpolate(a, b, 0.5)
    e = interpolate(b, c, 0.5)
    split = interpolate(d, e, 0.5)
    middle = (before + after) / 2
    yield from curve_chords((start, a, d, split), before, middle, remaining - 1)
    yield from curve_chords((split, e, c, end), middle, after, remaining - 1)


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
