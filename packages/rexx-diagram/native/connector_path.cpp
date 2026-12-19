/* cREXX License (MIT). Clearance-aware connector curves. */
#include "connector_path.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace diagram {
namespace {
constexpr double rounded_radius = 12;
constexpr double quarter_circle_handle = 0.5522847498307934;
constexpr double flowing_terminal_run = clearance + 2;
constexpr double flowing_handle_ratio = 0.8;
constexpr unsigned max_subdivisions = 8;

struct Leg {
    Point direction;
    double length = 0;
};

struct Cubic {
    Point start, control1, control2, end;
};

struct Box {
    double left, right, top, bottom;
};

Leg leg_between(Point start, Point end) {
    // Trim only exactly axial legs, keeping the new lines on the validated route.
    if (start.x != end.x && start.y != end.y) return {};
    const double dx = end.x - start.x, dy = end.y - start.y;
    const double length = std::max(std::abs(dx), std::abs(dy));
    if (length <= geometry_epsilon || !std::isfinite(length)) return {};
    return {{dx / length, dy / length}, length};
}

bool right_angle(const Leg &a, const Leg &b) {
    return a.length > 0 && b.length > 0 &&
           (a.direction.x != 0) != (b.direction.x != 0);
}

Point along(Point start, const Leg &leg, double distance) {
    return {start.x + leg.direction.x * distance, start.y + leg.direction.y * distance};
}

double available_cutback(const Leg &leg, bool terminal, double terminal_run) {
    // Leave room for a second cutback on a leg shared by two curves.
    return terminal ? leg.length - terminal_run : leg.length / 2 - geometry_epsilon;
}

std::optional<Cubic> rounded_corner(Point corner, const Leg &in, const Leg &out,
                                    bool source_leg, bool target_leg) {
    if (!right_angle(in, out)) return std::nullopt;
    const double terminal_run = clearance + 2 * geometry_epsilon;
    const double radius = std::min({rounded_radius,
        available_cutback(in, source_leg, terminal_run),
        available_cutback(out, target_leg, terminal_run)});
    if (radius <= geometry_epsilon) return std::nullopt;
    const double control_offset = radius * (1 - quarter_circle_handle);
    return Cubic{along(corner, in, -radius), along(corner, in, -control_offset),
                 along(corner, out, control_offset), along(corner, out, radius)};
}

std::optional<Cubic> flowing_turns(Point first, Point second, const Leg &in, const Leg &middle,
                                   const Leg &out, bool source_leg, bool target_leg) {
    // Two opposite turns with parallel, forward legs admit a monotone S curve.
    if (!right_angle(in, middle) || in.direction.x != out.direction.x ||
        in.direction.y != out.direction.y) return std::nullopt;
    const double before = std::min(middle.length, available_cutback(in, source_leg, flowing_terminal_run));
    const double after = std::min(middle.length, available_cutback(out, target_leg, flowing_terminal_run));
    if (before <= geometry_epsilon || after <= geometry_epsilon) return std::nullopt;
    return Cubic{along(first, in, -before), along(first, in, -before * (1 - flowing_handle_ratio)),
                 along(second, out, after * (1 - flowing_handle_ratio)), along(second, out, after)};
}

Point midpoint(Point a, Point b) {
    return {a.x / 2 + b.x / 2, a.y / 2 + b.y / 2};
}

Box control_bounds(const Cubic &curve) {
    const auto x = std::minmax({curve.start.x, curve.control1.x, curve.control2.x, curve.end.x});
    const auto y = std::minmax({curve.start.y, curve.control1.y, curve.control2.y, curve.end.y});
    return {x.first, x.second, y.first, y.second};
}

bool separated(const Box &a, const Box &b) {
    return a.right <= b.left || a.left >= b.right ||
           a.bottom <= b.top || a.top >= b.bottom;
}

bool contains(const Box &box, Point point) {
    return point.x > box.left && point.x < box.right &&
           point.y > box.top && point.y < box.bottom;
}

bool avoids(const Cubic &curve, const Box &box, unsigned remaining) {
    // A Bézier is contained in its control hull. Prove both halves when
    // the initial bounds overlap. An unresolved overlap rejects the curve.
    if (separated(control_bounds(curve), box)) return true;
    if (remaining == 0 || contains(box, curve.start) || contains(box, curve.end)) return false;
    const Point a = midpoint(curve.start, curve.control1);
    const Point b = midpoint(curve.control1, curve.control2);
    const Point c = midpoint(curve.control2, curve.end);
    const Point d = midpoint(a, b);
    const Point e = midpoint(b, c);
    const Point split = midpoint(d, e);
    return avoids({curve.start, a, d, split}, box, remaining - 1) &&
           avoids({split, e, c, curve.end}, box, remaining - 1);
}

template<typename Rectangle>
Box clearance_box(const Rectangle &rectangle, double buffer = clearance) {
    return {rectangle.position.x - buffer, rectangle.position.x + rectangle.width + buffer,
            rectangle.position.y - buffer, rectangle.position.y + rectangle.height + buffer};
}

bool clear_curve(const Cubic &curve, const std::vector<Box> &obstacles) {
    double scale = 0;
    for (Point point : {curve.start, curve.control1, curve.control2, curve.end}) {
        if (!std::isfinite(point.x) || !std::isfinite(point.y)) return false;
        scale = std::max({scale, std::abs(point.x), std::abs(point.y)});
    }
    // Each subdivision uses three midpoint levels. Pad outwards to cover
    // their accumulated floating-point error as well as rectangle arithmetic.
    const double margin = geometry_epsilon +
        (3 * max_subdivisions + 2) * std::numeric_limits<double>::epsilon() * scale;
    const Box bounds = control_bounds(curve);
    for (const auto &box : obstacles) {
        // Original bounds use the actual control points, so they can touch
        // the clearance boundary. Box arithmetic is within geometry_epsilon.
        if (separated(bounds, box)) continue;
        const Box padded{box.left - margin, box.right + margin,
                         box.top - margin, box.bottom + margin};
        if (!avoids(curve, padded, max_subdivisions)) return false;
    }
    return true;
}

void append_line(std::vector<PathCommand> &path, Point end) {
    const Point previous = path.back().end;
    if (previous.x != end.x || previous.y != end.y) path.push_back({'L', end, {}, {}});
}

void append_curve(std::vector<PathCommand> &path, const Cubic &curve) {
    append_line(path, curve.start);
    path.push_back({'C', curve.end, curve.control1, curve.control2});
}
} // namespace

std::vector<PathCommand> connector_path(const Snapshot &snapshot, const Edge &edge,
                                        ConnectorStyle style, const std::vector<std::size_t> &blocked_frames) {
    const auto &points = edge.points;
    if (points.empty()) return {};
    std::vector<PathCommand> path{{'M', points.front(), {}, {}}};
    path.reserve(points.size());
    if (style == ConnectorStyle::Square || points.size() < 3) {
        for (std::size_t i = 1; i < points.size(); ++i) append_line(path, points[i]);
        return path;
    }

    std::vector<Box> obstacles;
    obstacles.reserve(snapshot.nodes.size() + blocked_frames.size());
    for (std::size_t i = 0; i < snapshot.nodes.size(); ++i) {
        const double buffer = edge.has_node_endpoint(i) ? clearance : edge.requested_clearance.value_or(clearance);
        obstacles.push_back(clearance_box(snapshot.nodes[i], buffer));
    }
    for (const std::size_t frame : blocked_frames)
        obstacles.push_back(clearance_box(snapshot.containers[frame]));

    std::vector<Leg> legs;
    legs.reserve(points.size() - 1);
    for (std::size_t i = 1; i < points.size(); ++i)
        legs.push_back(leg_between(points[i - 1], points[i]));
    // Curve control points stay on the adjacent legs. When a route is inside
    // an enclosing endpoint frame, its convex frame bounds also contain the curve.
    for (std::size_t i = 1; i + 1 < points.size(); ++i) {
        if (style == ConnectorStyle::Flowing && i + 2 < points.size()) {
            const auto flow = flowing_turns(points[i], points[i + 1], legs[i - 1], legs[i],
                                            legs[i + 1], i == 1, i + 3 == points.size());
            if (flow && clear_curve(*flow, obstacles)) {
                append_curve(path, *flow);
                ++i;
                continue;
            }
        }
        const auto round = rounded_corner(points[i], legs[i - 1], legs[i],
                                          i == 1, i + 2 == points.size());
        if (round && clear_curve(*round, obstacles)) append_curve(path, *round);
        else append_line(path, points[i]);
    }
    append_line(path, points.back());
    return path;
}
} // namespace diagram
