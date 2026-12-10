/* cREXX License (MIT). Constrained refinement of resolved node positions. */
#include "diagram_refinement.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <utility>

namespace diagram {
namespace {
using Real = long double;
constexpr Real tolerance = geometry_epsilon / 16;
constexpr std::size_t unassigned = std::numeric_limits<std::size_t>::max();

[[noreturn]] void conflict(const char *operation, std::string message, std::vector<std::string_view> ids) {
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    if (!ids.empty()) {
        message += " (constraints:";
        for (const auto id : ids) message += " '" + std::string(id) + "'";
        message += ')';
    }
    throw Error({-1, operation, ids.empty() ? "" : std::string(ids.front()), std::move(message)});
}

struct Equality {
    std::size_t neighbor;
    Real offset;
    std::string_view id;
};
struct Group {
    Real lower = -position_limit, upper = position_limit;
    std::size_t pinned = unassigned;
    std::vector<std::string_view> relations;
};
struct Difference {
    std::size_t first, second;
    Real gap;
    std::string_view id;
};
struct NodeCoordinate {
    std::size_t group = unassigned;
    Real offset = 0;
};

class AxisModel {
public:
    AxisModel(const LayoutInput &input, Axis axis, const char *operation)
        : coordinates(input.nodes.size()), axis_(axis), operation_(operation) {
        std::vector<std::vector<Equality>> equalities(input.nodes.size());
        const auto align = [&](std::size_t first, std::size_t second) {
            return (static_cast<Real>(axis_extent(input.nodes[first], axis)) -
                axis_extent(input.nodes[second], axis)) / 2;
        };
        const auto join = [&](std::size_t first, std::size_t second, Real offset, std::string_view id) {
            equalities[first].push_back({second, offset, id});
            equalities[second].push_back({first, -offset, id});
        };
        for (const auto &above : input.constraints)
            join(above.upper, above.lower, axis == Axis::X ? align(above.upper, above.lower) :
                static_cast<Real>(input.nodes[above.upper].height) + above.gap, above.id);
        for (const auto &relation : input.axis_relations)
            if (relation.axis == axis && !relation.gap)
                join(relation.first, relation.second, align(relation.first, relation.second), relation.id);

        // An equality component has one translating coordinate. Each member keeps
        // its offset from the component's first node throughout the solve.
        for (std::size_t first = 0; first < input.nodes.size(); ++first) {
            if (coordinates[first].group != unassigned) continue;
            const auto index = groups.size();
            auto &group = groups.emplace_back();
            coordinates[first] = {index, 0};
            std::vector<std::size_t> members{first};
            for (std::size_t at = 0; at < members.size(); ++at) {
                const auto node = members[at];
                const auto offset = coordinates[node].offset;
                for (const auto &relation : equalities[node]) {
                    const auto next_offset = offset + relation.offset;
                    auto &next = coordinates[relation.neighbor];
                    group.relations.push_back(relation.id);
                    if (next.group == unassigned) {
                        if (std::abs(next_offset) > 2 * position_limit + geometry_epsilon)
                            conflict(operation_, "equality places node '" + input.nodes[relation.neighbor].id +
                                "' outside coordinate bounds", group.relations);
                        next = {index, next_offset};
                        members.push_back(relation.neighbor);
                    } else if (std::abs(next.offset - next_offset) > geometry_epsilon) {
                        conflict(operation_, "incompatible equality offsets at nodes '" + input.nodes[node].id +
                            "' and '" + input.nodes[relation.neighbor].id + "'", group.relations);
                    }
                }
                group.lower = std::max(group.lower, -position_limit - offset);
                group.upper = std::min(group.upper, position_limit - offset);
            }
            for (const auto node : members) {
                if (!(input.nodes[node].pin_mask() & axis_bit(axis_))) continue;
                const auto pin = coordinate(input.nodes[node].anchor, axis_) - coordinates[node].offset;
                if (pin < group.lower - tolerance || pin > group.upper + tolerance) {
                    const auto reason = group.pinned == unassigned ? "pin on node '" + input.nodes[node].id +
                        "' puts a related node outside coordinate bounds" : "incompatible pins on nodes '" +
                        input.nodes[group.pinned].id + "' and '" + input.nodes[node].id + "'";
                    if (group.relations.empty())
                        throw Error({-1, operation_, input.nodes[node].id, reason});
                    conflict(operation_, reason, group.relations);
                }
                if (group.pinned == unassigned) {
                    group.lower = group.upper = pin;
                    group.pinned = node;
                }
            }
            if (group.lower > group.upper)
                conflict(operation_, "equality component is outside coordinate bounds", group.relations);
        }
        for (const auto &relation : input.axis_relations) {
            if (relation.axis != axis || !relation.gap) continue;
            const auto a = coordinates[relation.first], b = coordinates[relation.second];
            if (*relation.gap > 2 * position_limit)
                conflict(operation_, "separation exceeds the world bounds between nodes '" +
                    input.nodes[relation.first].id + "' and '" + input.nodes[relation.second].id + "'", {relation.id});
            const Real gap = static_cast<Real>(*relation.gap) + axis_extent(input.nodes[relation.first], axis) +
                a.offset - b.offset;
            if (a.group != b.group) {
                differences.push_back({a.group, b.group, gap, relation.id});
            } else if (gap > geometry_epsilon) {
                auto ids = groups[a.group].relations;
                ids.push_back(relation.id);
                conflict(operation_, "separation conflicts with equality between nodes '" +
                    input.nodes[relation.first].id + "' and '" + input.nodes[relation.second].id + "'", std::move(ids));
            }
        }
        check_feasibility(input);
        propagate_bounds();
    }

    std::vector<NodeCoordinate> coordinates;
    std::vector<Group> groups;
    std::vector<Difference> differences;

    // Dykstra projection gives the weighted closest feasible coordinates for
    // each trial. Corrections keep earlier projections in the objective.
    void project(std::vector<Real> &positions, const std::vector<Real> &mass) const {
        if (differences.empty()) {
            for (std::size_t i = 0; i < groups.size(); ++i)
                positions[i] = std::clamp(positions[i], groups[i].lower, groups[i].upper);
            return;
        }
        std::vector<Real> box_correction(groups.size()), pair_correction(differences.size());
        for (std::size_t sweep = 0; sweep < 65536; ++sweep) {
            for (std::size_t i = 0; i < groups.size(); ++i) {
                const Real corrected = positions[i] + box_correction[i];
                positions[i] = std::clamp(corrected, groups[i].lower, groups[i].upper);
                box_correction[i] = corrected - positions[i];
            }
            Real largest_adjustment = 0;
            for (std::size_t i = 0; i < differences.size(); ++i) {
                const auto &relation = differences[i];
                const auto a = relation.first, b = relation.second;
                const bool fixed_a = groups[a].lower == groups[a].upper;
                const bool fixed_b = groups[b].lower == groups[b].upper;
                if (fixed_a && fixed_b) continue;
                const Real corrected = pair_correction[i] + (relation.gap - (positions[b] - positions[a]));
                const Real multiplier = std::max(0.0L, corrected);
                const Real delta = multiplier - pair_correction[i];
                pair_correction[i] = multiplier;
                const Real total = mass[a] + mass[b];
                const Real move_a = delta * (fixed_a ? 0 : fixed_b ? 1 : mass[b] / total);
                const Real move_b = delta * (fixed_b ? 0 : fixed_a ? 1 : mass[a] / total);
                positions[a] -= move_a;
                positions[b] += move_b;
                largest_adjustment = std::max({largest_adjustment, std::abs(move_a), std::abs(move_b)});
            }
            if (largest_adjustment > tolerance) continue;
            bool feasible = true;
            for (std::size_t i = 0; i < groups.size(); ++i) {
                const Real fitted = std::clamp(positions[i], groups[i].lower, groups[i].upper);
                if (std::abs(fitted - positions[i]) > tolerance) feasible = false;
            }
            if (feasible && std::all_of(differences.begin(), differences.end(), [&](const Difference &relation) {
                return positions[relation.second] - positions[relation.first] + tolerance >= relation.gap;
            })) {
                for (std::size_t i = 0; i < groups.size(); ++i)
                    positions[i] = std::clamp(positions[i], groups[i].lower, groups[i].upper);
                return;
            }
        }
        std::vector<std::string_view> ids;
        for (const auto &relation : differences) ids.push_back(relation.id);
        conflict(operation_, "could not converge while projecting hard separations", std::move(ids));
    }

private:
    Axis axis_;
    const char *operation_;

    // A fixed coordinate can constrain more distant groups by way of
    // separations. Tightening those implied bounds before projection
    // avoids transferring that correction through each node by weight.
    void propagate_bounds() {
        for (std::size_t pass = 0; pass < groups.size(); ++pass) {
            bool changed = false;
            for (const auto &relation : differences) {
                auto &a = groups[relation.first], &b = groups[relation.second];
                const auto lower = std::clamp(a.lower + relation.gap, b.lower, b.upper);
                const auto upper = std::clamp(b.upper - relation.gap, a.lower, a.upper);
                changed = changed || lower != b.lower || upper != a.upper;
                b.lower = lower;
                a.upper = upper;
            }
            if (!changed) break;
        }
    }

    void check_feasibility(const LayoutInput &input) const {
        if (differences.empty()) return;
        const std::size_t origin = groups.size();
        auto arcs = differences;
        for (std::size_t i = 0; i < groups.size(); ++i) {
            arcs.push_back({origin, i, groups[i].lower, {}});
            arcs.push_back({i, origin, -groups[i].upper, {}});
        }
        // Feasible difference constraints have no positive cycle, including
        // cycles through the common origin used to express bounds and pins.
        std::vector<Real> longest(origin + 1);
        std::vector<std::size_t> predecessor(origin + 1, unassigned);
        std::size_t updated = unassigned;
        for (std::size_t pass = 0; pass <= origin; ++pass) {
            updated = unassigned;
            for (std::size_t i = 0; i < arcs.size(); ++i) {
                const auto &arc = arcs[i];
                const Real proposed = longest[arc.first] + arc.gap;
                if (proposed <= longest[arc.second] + tolerance) continue;
                longest[arc.second] = proposed;
                predecessor[arc.second] = i;
                updated = arc.second;
            }
            if (updated == unassigned) return;
        }
        for (std::size_t i = 0; i <= origin; ++i) updated = arcs[predecessor[updated]].first;
        std::vector<std::string_view> ids;
        std::string message = "incompatible hard separations";
        for (auto node = updated;;) {
            const auto &arc = arcs[predecessor[node]];
            if (!arc.id.empty()) ids.push_back(arc.id);
            if (node != origin) {
                const auto &group = groups[node];
                ids.insert(ids.end(), group.relations.begin(), group.relations.end());
                if (group.pinned != unassigned)
                    message += " with pin on node '" + input.nodes[group.pinned].id + "'";
            }
            node = arc.first;
            if (node == updated) break;
        }
        conflict(operation_, std::move(message), std::move(ids));
    }
};

struct SoftAxis {
    const AxisModel &model;
    std::vector<Real> position, mass, moment, step_mass, gradient;
    std::vector<std::size_t> translation;

    explicit SoftAxis(const AxisModel &axis)
        : model(axis), position(axis.groups.size()), mass(position.size()), moment(position.size()),
          step_mass(position.size()), gradient(position.size()), translation(position.size()) {
        std::iota(translation.begin(), translation.end(), std::size_t{0});
        for (const auto &relation : model.differences) connect(relation.first, relation.second);
    }

    void add_target(std::size_t node, Real target, Real weight) {
        const auto [group, offset] = model.coordinates[node];
        mass[group] += weight;
        moment[group] += (target - offset) * weight;
    }
    void start() {
        for (std::size_t i = 0; i < mass.size(); ++i) position[i] = moment[i] / mass[i];
        model.project(position, mass);
        step_mass = mass;
    }
    void add_spring_mass(std::size_t first, std::size_t second, Real weight) {
        const auto a = model.coordinates[first].group, b = model.coordinates[second].group;
        if (a == b) return;
        step_mass[a] += 2 * weight;
        step_mass[b] += 2 * weight;
        connect(a, b);
    }
    std::size_t root(std::size_t group) const {
        while (translation[group] != group) group = translation[group];
        return group;
    }
    void connect(std::size_t a, std::size_t b) {
        translation[root(b)] = root(a);
    }
    void finish_connecting() {
        for (std::size_t i = 0; i < translation.size(); ++i) translation[i] = root(i);
    }
    void center(std::vector<Real> &trial) const {
        struct Translation {
            Real gradient = 0, weight = 0;
            Real lower = -2 * position_limit, upper = 2 * position_limit;
        };
        std::vector<Translation> components(trial.size());
        for (std::size_t i = 0; i < trial.size(); ++i) {
            auto &component = components[translation[i]];
            component.gradient += moment[i] - mass[i] * trial[i];
            component.weight += mass[i];
            component.lower = std::max(component.lower, model.groups[i].lower - trial[i]);
            component.upper = std::min(component.upper, model.groups[i].upper - trial[i]);
        }
        // Translation preserves spring lengths and separations within the
        // component. Choose its optimal movement cost directly, including
        // the range allowed by pins and the world bounds.
        for (auto &component : components)
            if (component.weight > 0)
                component.gradient = std::clamp(component.gradient / component.weight, component.lower, component.upper);
        for (std::size_t i = 0; i < trial.size(); ++i)
            trial[i] = std::clamp(trial[i] + components[translation[i]].gradient,
                model.groups[i].lower, model.groups[i].upper);
    }
    Real difference(std::size_t first, std::size_t second) const {
        const auto a = model.coordinates[first], b = model.coordinates[second];
        return (position[b.group] - position[a.group]) + (b.offset - a.offset);
    }
    bool free_difference(std::size_t first, std::size_t second) const {
        const auto a = model.coordinates[first].group, b = model.coordinates[second].group;
        return a != b && (model.groups[a].lower < model.groups[a].upper ||
            model.groups[b].lower < model.groups[b].upper);
    }
    void start_gradient() {
        for (std::size_t i = 0; i < mass.size(); ++i) gradient[i] = mass[i] * position[i] - moment[i];
    }
    void add_spring_gradient(std::size_t first, std::size_t second, Real derivative) {
        const auto a = model.coordinates[first].group, b = model.coordinates[second].group;
        if (a == b) return;
        gradient[a] -= derivative;
        gradient[b] += derivative;
    }
    Real step(const char *operation) {
        auto trial = position;
        for (std::size_t i = 0; i < mass.size(); ++i) {
            trial[i] -= gradient[i] / step_mass[i];
            if (!std::isfinite(trial[i])) conflict(operation, "spring refinement exceeds numeric range", {});
        }
        model.project(trial, step_mass);
        center(trial);
        Real change = 0;
        for (std::size_t i = 0; i < mass.size(); ++i) change = std::max(change, std::abs(trial[i] - position[i]));
        position.swap(trial);
        return change;
    }
    double point(std::size_t index) const {
        const auto [group, offset] = model.coordinates[index];
        return std::clamp(static_cast<double>(position[group] + offset), -position_limit, position_limit);
    }
};

std::pair<Real, Real> center_delta(const LayoutInput &input, const Edge &edge, const SoftAxis &x, const SoftAxis &y) {
    const auto a = edge.source, b = edge.target;
    return {x.difference(a, b) + (input.nodes[b].width - input.nodes[a].width) / 2,
            y.difference(a, b) + (input.nodes[b].height - input.nodes[a].height) / 2};
}

bool transverse_descent(const LayoutInput &input, const std::vector<const EdgeLength *> &springs,
    Real normalizer, SoftAxis &x, SoftAxis &y) {
    std::vector<Real> before_lengths;
    for (const auto spring : springs) {
        const auto [dx, dy] = center_delta(input, input.edges[spring->edge], x, y);
        before_lengths.push_back(std::hypot(dx, dy));
    }
    const auto improves = [&](const SoftAxis &axis, const std::vector<Real> &before) {
        // Differences of squares retain small changes near a stationary point.
        Real change = 0;
        for (std::size_t i = 0; i < before.size(); ++i) {
            const auto after = axis.position[i];
            change += (after - before[i]) * ((axis.mass[i] * after - axis.moment[i]) +
                                           (axis.mass[i] * before[i] - axis.moment[i]));
        }
        for (std::size_t i = 0; i < springs.size(); ++i) {
            const auto &spring = *springs[i];
            const auto [dx, dy] = center_delta(input, input.edges[spring.edge], x, y);
            const Real after = std::hypot(dx, dy), prior = before_lengths[i];
            const Real weight = spring.weight / normalizer, delta = after - prior;
            change += delta * (weight * (after - spring.length)) + delta * (weight * (prior - spring.length));
        }
        return change < -tolerance * tolerance;
    };
    std::vector<bool> tried_x(x.position.size()), tried_y(y.position.size());
    const auto probe = [&](SoftAxis &axis, std::vector<bool> &tried, const Edge &edge) {
        if (!axis.free_difference(edge.source, edge.target)) return false;
        const auto before = axis.position;
        for (const auto endpoint : {edge.target, edge.source}) {
            const auto group = axis.model.coordinates[endpoint].group;
            if (tried[group] || axis.model.groups[group].lower == axis.model.groups[group].upper) continue;
            tried[group] = true;
            for (const Real shift : {1.0L, -1.0L, 0.01L, -0.01L}) {
                axis.position = before;
                axis.position[group] += shift;
                axis.model.project(axis.position, axis.step_mass);
                if (improves(axis, before)) return true;
            }
        }
        axis.position = before;
        return false;
    };
    // A compressed spring can be stationary along its current direction
    // while moving perpendicular to it improves the full objective.
    for (std::size_t i = 0; i < springs.size(); ++i) {
        if (springs[i]->length - before_lengths[i] <= tolerance) continue;
        const auto &edge = input.edges[springs[i]->edge];
        const auto [dx, dy] = center_delta(input, edge, x, y);
        if ((std::abs(dx) <= tolerance && probe(x, tried_x, edge)) ||
            (std::abs(dy) <= tolerance && probe(y, tried_y, edge))) return true;
    }
    return false;
}
} // namespace

bool uses_general_refinement(const LayoutInput &input) {
    return !input.axis_relations.empty() || !input.axis_preferences.empty() ||
        std::any_of(input.edge_lengths.begin(), input.edge_lengths.end(), [](const EdgeLength &spring) {
            return spring.weight > 0;
        }) ||
        std::any_of(input.nodes.begin(), input.nodes.end(), [](const Node &node) {
            return node.pin_mask() != 0 && node.pin_mask() != 3;
        });
}

void solve_refinement(const LayoutInput &input, std::vector<Point> &points, const char *operation,
    const Preference *preference, std::size_t preferred_node) {
    const AxisModel horizontal(input, Axis::X, operation), vertical(input, Axis::Y, operation);
    SoftAxis x(horizontal), y(vertical);
    Real normalizer = preference ? preference->weight : 0;
    for (const auto &node : input.nodes) normalizer = std::max(normalizer, static_cast<Real>(node.movement_weight));
    for (const auto &spring : input.edge_lengths) normalizer = std::max(normalizer, static_cast<Real>(spring.weight));
    for (const auto &goal : input.axis_preferences) normalizer = std::max(normalizer, static_cast<Real>(goal.weight));
    for (std::size_t i = 0; i < input.nodes.size(); ++i) {
        const Real weight = input.nodes[i].movement_weight / normalizer;
        if (weight == 0) throw Error({-1, operation, input.nodes[i].id, "movement weight exceeds numeric range of solve"});
        x.add_target(i, points[i].x, weight);
        y.add_target(i, points[i].y, weight);
    }
    if (preference) {
        const Real weight = preference->weight / normalizer;
        x.add_target(preferred_node, preference->target.x, weight);
        y.add_target(preferred_node, preference->target.y, weight);
    }
    for (const auto &goal : input.axis_preferences) {
        auto &axis = goal.axis == Axis::X ? x : y;
        axis.add_target(goal.node, goal.target, goal.weight / normalizer);
    }
    x.start();
    y.start();
    std::vector<const EdgeLength *> active_springs;
    for (const auto &spring : input.edge_lengths) {
        if (spring.weight == 0) continue;
        const auto &edge = input.edges[spring.edge];
        const auto weight = spring.weight / normalizer;
        x.add_spring_mass(edge.source, edge.target, weight);
        y.add_spring_mass(edge.source, edge.target, weight);
        active_springs.push_back(&spring);
    }
    if (!active_springs.empty()) {
        x.finish_connecting();
        y.finish_connecting();
        // Majorize each radial error with a squared difference aimed at the
        // desired radius along its current direction. A diagonal quadratic
        // upper bound permits a projected step with simultaneous springs.
        bool converged = false;
        for (std::size_t iteration = 0; iteration < 4096; ++iteration) {
            x.start_gradient();
            y.start_gradient();
            for (const auto spring : active_springs) {
                const auto &edge = input.edges[spring->edge];
                const auto a = edge.source, b = edge.target;
                const auto [dx, dy] = center_delta(input, edge, x, y);
                const Real length = std::hypot(dx, dy);
                const Real force = (spring->weight / normalizer) * (length - spring->length);
                // Coincident centres have no radial direction; choose a
                // movable axis in stable endpoint order.
                const bool use_x = x.free_difference(a, b) || !y.free_difference(a, b);
                x.add_spring_gradient(a, b, force * (length > 0 ? dx / length : use_x ? 1 : 0));
                y.add_spring_gradient(a, b, force * (length > 0 ? dy / length : use_x ? 0 : 1));
            }
            const Real dx = x.step(operation), dy = y.step(operation);
            if (std::max(dx, dy) <= tolerance && !transverse_descent(input, active_springs, normalizer, x, y)) {
                converged = true;
                break;
            }
        }
        if (!converged) {
            std::vector<std::string_view> ids;
            for (const auto spring : active_springs) ids.push_back(spring->id);
            conflict(operation, "could not converge while refining preferred edge lengths", std::move(ids));
        }
    }
    for (std::size_t i = 0; i < points.size(); ++i) {
        const auto &node = input.nodes[i];
        points[i] = {node.pin_mask() & 1 ? node.anchor.x : x.point(i),
                     node.pin_mask() & 2 ? node.anchor.y : y.point(i)};
    }
}
} // namespace diagram
