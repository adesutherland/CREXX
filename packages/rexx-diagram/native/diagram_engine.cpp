/* cREXX License (MIT). Graphviz placement and libavoid routing adapters. */
#include "diagram_engine.hpp"
#include "connector_path.hpp"
#include <cgraph.h>
#include <gvc.h>
#include <libavoid/libavoid.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <map>
#include <mutex>
#include <sstream>
#include <utility>

namespace diagram {
namespace {
constexpr double position_limit = 100000000;
constexpr double container_title_height = 20;
constexpr std::size_t no_index = std::numeric_limits<std::size_t>::max();
constexpr std::pair<std::string_view, ConnectorStyle> connector_styles[] = {
    {"square", ConnectorStyle::Square},
    {"rounded", ConnectorStyle::Rounded},
    {"flowing", ConnectorStyle::Flowing},
};
std::mutex graphviz_mutex;
std::string *graphviz_message = nullptr; // Only accessed under graphviz_mutex.
std::atomic_uint64_t next_identity{1};

[[noreturn]] void fail(int code, const std::string &operation,
                       const std::string &id, const std::string &message) {
    throw Error({code, operation, id, message});
}
void require_open(const Document &document, const char *operation) {
    if (document.closed) fail(-2, operation, "", "document is closed");
}
template<typename Object>
std::optional<std::size_t> object_index(const std::vector<Object> &objects, const std::string &id) {
    for (std::size_t i = 0; i < objects.size(); ++i) if (objects[i].id == id) return i;
    return std::nullopt;
}
std::size_t node_index(const Document &document, const std::string &id) {
    for (std::size_t i = 0; i < document.nodes.size(); ++i)
        if (document.nodes[i].id == id) return i;
    fail(-1, "add_edge", id, "unknown node ID");
}
std::size_t find_node(const std::vector<Node> &nodes, const std::string &id, const char *operation) {
    for (std::size_t i = 0; i < nodes.size(); ++i) if (nodes[i].id == id) return i;
    fail(-1, operation, valid_text(id, 256, false) ? id : "", "unknown node ID");
}
void advance_revision(Document &document) {
    if (document.revision == std::numeric_limits<std::int64_t>::max())
        fail(-4, "edit", "", "document revision exhausted");
    ++document.revision;
}
bool bounded(Point point) {
    return std::isfinite(point.x) && std::isfinite(point.y) &&
           std::abs(point.x) <= position_limit && std::abs(point.y) <= position_limit;
}
template<typename A, typename B>
bool overlaps(const A &a, Point ap, const B &b, Point bp) {
    return ap.x + a.width > bp.x + geometry_epsilon && bp.x + b.width > ap.x + geometry_epsilon &&
           ap.y + a.height > bp.y + geometry_epsilon && bp.y + b.height > ap.y + geometry_epsilon;
}
bool near(double a, double b) { return std::abs(a - b) <= geometry_epsilon; }
bool near(Point a, Point b) { return near(a.x, b.x) && near(a.y, b.y); }
bool matches_above(const Node &upper, Point up, const Node &lower, Point down, double gap) {
    return near(up.x + upper.width / 2, down.x + lower.width / 2) &&
           near(down.y - up.y - upper.height, gap);
}
[[noreturn]] void fail_constraints(const std::vector<AboveConstraint> &constraints,
    const char *operation, std::vector<std::size_t> involved, std::string message) {
    std::sort(involved.begin(), involved.end());
    involved.erase(std::unique(involved.begin(), involved.end()), involved.end());
    message += " (constraints:";
    for (const auto index : involved) message += " '" + constraints[index].id + "'";
    fail(-1, operation, constraints[involved.front()].id, message + ')');
}
void validate_nodes(const std::vector<Node> &nodes, bool enforce_pins = true,
                    const char *operation = "reflow", const LayoutInput *input = nullptr) {
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        if (!bounded(nodes[i].position)) fail(-1, operation, nodes[i].id, "invalid or out-of-range position");
        if (enforce_pins && nodes[i].pinned && !near(nodes[i].position, nodes[i].anchor))
            fail(-1, operation, nodes[i].id, "candidate violates an exact pin");
        for (std::size_t j = 0; j < i; ++j) {
            if (!overlaps(nodes[i], nodes[i].position, nodes[j], nodes[j].position)) continue;
            if (input) {
                std::vector<std::size_t> involved;
                for (std::size_t link = 0; link < input->constraints.size(); ++link) {
                    const auto &relation = input->constraints[link];
                    if (relation.upper == i || relation.lower == i || relation.upper == j || relation.lower == j)
                        involved.push_back(link);
                }
                if (!involved.empty()) fail_constraints(input->constraints, operation, std::move(involved),
                    "node '" + nodes[i].id + "' overlaps node '" + nodes[j].id + "'");
            }
            fail(-1, operation, nodes[i].id, "node overlaps " + nodes[j].id);
        }
    }
}
struct Bounds {
    Point top_left, bottom_right;
};
void include_bounds(std::optional<Bounds> &bounds, Point origin, double width, double height) {
    const Point corner{origin.x + width, origin.y + height};
    if (!bounds) {
        bounds = Bounds{origin, corner};
        return;
    }
    bounds->top_left.x = std::min(bounds->top_left.x, origin.x);
    bounds->top_left.y = std::min(bounds->top_left.y, origin.y);
    bounds->bottom_right.x = std::max(bounds->bottom_right.x, corner.x);
    bounds->bottom_right.y = std::max(bounds->bottom_right.y, corner.y);
}
void fit_containers(const std::vector<Node> &nodes, std::vector<Container> &containers,
                    bool require_complete, const char *operation) {
    if (containers.empty()) return;

    const auto root = containers.size();
    std::vector<std::vector<std::size_t>> child_frames(root + 1);
    std::vector<std::optional<Bounds>> bounds(root);
    for (std::size_t i = 0; i < containers.size(); ++i)
        child_frames[containers[i].parent.value_or(root)].push_back(i);
    for (const auto &node : nodes) if (node.parent)
        include_bounds(bounds[*node.parent], node.position, node.width, node.height);

    // A parent-first walk of the validated forest gives an iterative bottom-up sizing order.
    auto order = child_frames[root];
    order.reserve(root);
    for (std::size_t i = 0; i < order.size(); ++i) {
        const auto &children = child_frames[order[i]];
        order.insert(order.end(), children.begin(), children.end());
    }
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        const auto index = *it;
        auto &frame = containers[index];
        if (!bounds[index]) {
            if (require_complete) fail(-1, operation, frame.id, "empty container has no geometry");
            frame.position = {};
            frame.width = frame.height = 0;
            continue;
        }
        const auto &box = *bounds[index];
        frame.position = {box.top_left.x - frame.padding, box.top_left.y - frame.padding - container_title_height};
        const Point corner{box.bottom_right.x + frame.padding, box.bottom_right.y + frame.padding};
        if (!bounded(frame.position) || !bounded(corner))
            fail(-1, operation, frame.id, "container is outside the world bounds");
        frame.width = corner.x - frame.position.x;
        frame.height = corner.y - frame.position.y;
        if (frame.parent) include_bounds(bounds[*frame.parent], frame.position, frame.width, frame.height);
    }

    // Containment makes any unrelated overlap visible between siblings at some level.
    for (const auto &siblings : child_frames) {
        for (std::size_t i = 0; i < siblings.size(); ++i) {
            if (!bounds[siblings[i]]) continue;
            const auto &frame = containers[siblings[i]];
            for (const auto &node : nodes)
                if (node.parent == frame.parent && overlaps(frame, frame.position, node, node.position))
                    fail(-1, operation, frame.id, "container overlaps unrelated node " + node.id);
            for (std::size_t j = 0; j < i; ++j) {
                if (!bounds[siblings[j]]) continue;
                const auto &other = containers[siblings[j]];
                if (overlaps(frame, frame.position, other, other.position))
                    fail(-1, operation, frame.id, "container overlaps sibling container " + other.id);
            }
        }
    }
}
bool cyclic(const std::vector<Node> &nodes, const std::vector<Edge> &edges) {
    std::vector<std::size_t> degree(nodes.size(), 0), ready;
    for (const auto &edge : edges) ++degree[edge.target];
    for (std::size_t i = 0; i < nodes.size(); ++i) if (degree[i] == 0) ready.push_back(i);
    for (std::size_t at = 0; at < ready.size(); ++at)
        for (const auto &edge : edges)
            if (edge.source == ready[at] && --degree[edge.target] == 0) ready.push_back(edge.target);
    return ready.size() != nodes.size();
}
void check_capabilities(const LayoutInput &input, int flags) {
    if (input.has_cycles && !(flags & 1)) fail(-6, "position", "", "positioner does not support cycles");
    if (input.settings.use_previous && !input.has_previous)
        fail(-5, "position", "", "previous positions are unavailable");
    if (input.settings.use_previous && !(flags & 2))
        fail(-6, "position", "", "positioner does not support requested previous-position seeding");
    if (!(flags & 4)) for (const auto &node : input.nodes)
        if (node.pinned) fail(-6, "position", node.id, "positioner does not support hard pins");
}
bool port_name(const std::string &port) { return port == "west" || port == "east"; }
Point port_position(const Node &node, const std::string &port) {
    return {node.position.x + (port == "east" ? node.width : 0),
            node.position.y + node.height / 2};
}
bool finite(Point p) { return std::isfinite(p.x) && std::isfinite(p.y); }

class AboveRelations {
public:
    explicit AboveRelations(const LayoutInput &input) : input_(input), incident_(input.nodes.size()) {
        for (std::size_t link = 0; link < input_.constraints.size(); ++link) {
            const auto &relation = input_.constraints[link];
            incident_[relation.upper].push_back(link);
            incident_[relation.lower].push_back(link);
        }
    }

    void validate(const std::vector<Node> &nodes, const char *operation) const {
        check_order(operation);
        for (std::size_t link = 0; link < input_.constraints.size(); ++link) {
            const auto &relation = input_.constraints[link];
            const auto &upper = nodes[relation.upper], &lower = nodes[relation.lower];
            if (!matches_above(upper, upper.position, lower, lower.position, relation.gap))
                fail_constraints(input_.constraints, operation, {link},
                    "node '" + upper.id + "' must be centered above node '" + lower.id +
                    "' at the requested edge gap");
        }
    }

    std::vector<std::size_t> solve(std::vector<Point> &points, const char *operation,
                                   std::size_t selected = no_index) const {
        check_order(operation);
        std::vector<bool> visited(input_.nodes.size());
        std::vector<std::size_t> parent(input_.nodes.size(), no_index);
        std::vector<long double> offset(input_.nodes.size());
        std::vector<std::size_t> selected_component;
        for (std::size_t first = 0; first < input_.nodes.size(); ++first) {
            if (visited[first]) continue;
            if (incident_[first].empty()) {
                if (input_.nodes[first].pinned) points[first] = input_.nodes[first].anchor;
                if (selected == first) selected_component = {first};
                continue;
            }
            auto component = collect_component(first, visited, parent, offset, operation);
            place_component(component, parent, offset, points, operation);
            if (std::find(component.begin(), component.end(), selected) != component.end())
                selected_component = std::move(component);
        }
        return selected_component;
    }

private:
    const LayoutInput &input_;
    std::vector<std::vector<std::size_t>> incident_;

    std::size_t other(std::size_t node, std::size_t link) const {
        const auto &relation = input_.constraints[link];
        return node == relation.upper ? relation.lower : relation.upper;
    }

    void check_order(const char *operation) const {
        enum class Mark { Unseen, Active, Done };
        std::vector<Mark> marks(input_.nodes.size(), Mark::Unseen);
        std::vector<std::size_t> parent(input_.nodes.size(), no_index);
        auto visit = [&](auto &walk, std::size_t node) -> void {
            marks[node] = Mark::Active;
            for (const auto link : incident_[node]) {
                const auto &relation = input_.constraints[link];
                if (relation.upper != node) continue;
                const auto lower = relation.lower;
                if (marks[lower] == Mark::Active) {
                    auto involved = path_between(node, lower, parent);
                    involved.push_back(link);
                    fail_constraints(input_.constraints, operation, std::move(involved),
                        "cyclic above relations at nodes '" + input_.nodes[node].id + "' and '" +
                        input_.nodes[lower].id + "'");
                }
                if (marks[lower] == Mark::Unseen) {
                    parent[lower] = link;
                    walk(walk, lower);
                }
            }
            marks[node] = Mark::Done;
        };
        for (std::size_t i = 0; i < input_.nodes.size(); ++i)
            if (marks[i] == Mark::Unseen) visit(visit, i);
    }

    std::vector<std::size_t> path_between(std::size_t from, std::size_t to,
                                         const std::vector<std::size_t> &parent) const {
        auto path_to_root = [&](std::size_t node) {
            std::vector<std::size_t> path;
            while (parent[node] != no_index) {
                const auto link = parent[node];
                path.push_back(link);
                node = other(node, link);
            }
            return path;
        };
        auto path = path_to_root(from), tail = path_to_root(to);
        while (!path.empty() && !tail.empty() && path.back() == tail.back()) {
            path.pop_back();
            tail.pop_back();
        }
        path.insert(path.end(), tail.begin(), tail.end());
        return path;
    }

    std::vector<std::size_t> collect_component(std::size_t first, std::vector<bool> &visited,
        std::vector<std::size_t> &parent, std::vector<long double> &offset, const char *operation) const {
        std::vector<std::size_t> component{first};
        visited[first] = true;
        for (std::size_t at = 0; at < component.size(); ++at) {
            const auto node = component[at];
            for (const auto link : incident_[node]) {
                const auto &relation = input_.constraints[link];
                const long double distance = input_.nodes[relation.upper].height +
                                             static_cast<long double>(relation.gap);
                if (distance > 2 * position_limit + geometry_epsilon)
                    fail_constraints(input_.constraints, operation, {link},
                        "edge gap between nodes '" + input_.nodes[relation.upper].id + "' and '" +
                        input_.nodes[relation.lower].id + "' exceeds the position bounds");
                const auto next = other(node, link);
                const auto next_offset = offset[node] + (node == relation.upper ? distance : -distance);
                if (!visited[next]) {
                    visited[next] = true;
                    offset[next] = next_offset;
                    parent[next] = link;
                    component.push_back(next);
                } else if (std::abs(offset[next] - next_offset) > geometry_epsilon) {
                    auto involved = path_between(node, next, parent);
                    involved.push_back(link);
                    fail_constraints(input_.constraints, operation, std::move(involved),
                        "incompatible edge gaps between nodes '" + input_.nodes[node].id + "' and '" +
                        input_.nodes[next].id + "'");
                }
            }
        }
        return component;
    }

    bool matches_neighbors(std::size_t index, Point point, const std::vector<Point> &points) const {
        for (const auto link : incident_[index]) {
            const auto &relation = input_.constraints[link];
            const auto up = relation.upper == index ? point : points[relation.upper];
            const auto down = relation.lower == index ? point : points[relation.lower];
            if (!matches_above(input_.nodes[relation.upper], up, input_.nodes[relation.lower], down, relation.gap))
                return false;
        }
        return true;
    }

    void place_component(const std::vector<std::size_t> &component,
        const std::vector<std::size_t> &parent, const std::vector<long double> &offset,
        std::vector<Point> &points, const char *operation) const {
        std::size_t pinned = no_index, terminal = no_index;
        bool unchanged = true;
        for (const auto index : component) {
            const auto &node = input_.nodes[index];
            if (node.pinned) {
                pinned = std::min(pinned, index);
                unchanged = unchanged && node.anchor.x == node.position.x && node.anchor.y == node.position.y;
            }
            if (std::none_of(incident_[index].begin(), incident_[index].end(), [&](std::size_t link) {
                return input_.constraints[link].upper == index;
            })) terminal = std::min(terminal, index);
            unchanged = unchanged && matches_neighbors(index, points[index], points);
        }

        // All nodes share the reference's horizontal centre. The weighted
        // graph traversal supplies each top edge's offset on the y axis.
        const auto reference = pinned == no_index ? terminal : pinned;
        const auto &reference_node = input_.nodes[reference];
        const auto origin = reference_node.pinned ? reference_node.anchor : reference_node.position;
        for (const auto index : component) {
            const auto &node = input_.nodes[index];
            const Point projected{origin.x + (reference_node.width - node.width) / 2,
                                  static_cast<double>(origin.y + (offset[index] - offset[reference]))};
            if (node.pinned && !near(projected, node.anchor))
                fail_constraints(input_.constraints, operation, path_between(index, reference, parent),
                    "incompatible pins on nodes '" + reference_node.id + "' and '" + node.id + "'");
            if (unchanged) continue;
            points[index] = node.pinned ? node.anchor : projected;
            if (!bounded(points[index]))
                fail_constraints(input_.constraints, operation, path_between(index, reference, parent),
                    "node '" + node.id + "' is outside the position bounds with reference node '" +
                    reference_node.id + "'");
        }
        if (unchanged) return;
        for (const auto index : component) {
            const auto &node = input_.nodes[index];
            if (!node.pinned && near(points[index], node.position) &&
                matches_neighbors(index, node.position, points)) points[index] = node.position;
        }
    }
};

struct Sweep {
    long double entry = -std::numeric_limits<long double>::infinity();
    long double exit = std::numeric_limits<long double>::infinity();
};

bool sweep_axis(Sweep &sweep, double origin, double extent, double fixed, double fixed_extent,
                double delta) {
    const long double separation = static_cast<long double>(fixed) - origin;
    // The rectangles overlap on this axis only inside this open interval of displacements.
    long double lower = separation - extent, upper = separation + fixed_extent;
    if (lower < 0 && upper > 0) {
        // Treat an initial intersection permitted by the geometry tolerance as contact.
        if (origin + extent <= fixed + geometry_epsilon) lower = 0;
        else if (fixed + fixed_extent <= origin + geometry_epsilon) upper = 0;
    }
    if (delta == 0) return lower < 0 && upper > 0;
    if (delta < 0) std::swap(lower, upper);
    sweep.entry = std::max(sweep.entry, lower / delta);
    sweep.exit = std::min(sweep.exit, upper / delta);
    return sweep.entry < sweep.exit;
}

double limit_at_world_bound(double origin, double delta, double fraction) {
    if (delta == 0) return fraction;
    const double distance = std::abs(std::copysign(position_limit, delta) - origin);
    fraction = std::min(fraction, distance / std::abs(delta));
    if (std::abs(std::fma(fraction, delta, origin)) <= position_limit) return fraction;
    // Round both the available distance and its quotient inward if rounding crossed the bound.
    return std::nextafter(std::nextafter(distance, 0.0) / std::abs(delta), 0.0);
}

void apply_preference(const std::vector<Node> &baseline, const std::vector<std::size_t> &component,
                      std::size_t selected, const Preference &preference, std::vector<Point> &points) {
    if (preference.weight == 0 || std::any_of(component.begin(), component.end(),
        [&](std::size_t index) { return baseline[index].pinned; })) return;

    const double mass = static_cast<double>(component.size());
    const double weight = preference.weight;
    const auto movement = [mass, weight](double distance) {
        // Preserve small displacements without forming a subnormal fraction first.
        return weight <= mass ? (distance * weight) / (mass + weight) : distance / (1 + mass / weight);
    };
    const Point origin = points[selected];
    const Point delta{movement(preference.target.x - origin.x), movement(preference.target.y - origin.y)};
    if (delta.x == 0 && delta.y == 0) return;

    std::vector<bool> moving(baseline.size());
    double fraction = 1;
    for (const auto member : component) {
        moving[member] = true;
        fraction = limit_at_world_bound(points[member].x, delta.x, fraction);
        fraction = limit_at_world_bound(points[member].y, delta.y, fraction);
    }
    for (const auto member : component) {
        const auto &node = baseline[member];
        for (std::size_t i = 0; i < baseline.size(); ++i) {
            if (moving[i]) continue;
            const auto &obstacle = baseline[i];
            Sweep sweep;
            if (sweep_axis(sweep, node.position.x, node.width, obstacle.position.x, obstacle.width, delta.x) &&
                sweep_axis(sweep, node.position.y, node.height, obstacle.position.y, obstacle.height, delta.y) &&
                sweep.exit > 0 && sweep.entry < fraction) {
                fraction = static_cast<double>(std::max(0.0L, sweep.entry));
            }
        }
    }
    if (fraction == 0) return;
    for (const auto member : component) {
        points[member] = {std::fma(fraction, delta.x, points[member].x),
                          std::fma(fraction, delta.y, points[member].y)};
    }
}

int capture_graphviz(char *message) noexcept {
    try {
        if (graphviz_message && graphviz_message->size() < 8192)
            graphviz_message->append(message, std::min<std::size_t>(
                    std::char_traits<char>::length(message), 8192 - graphviz_message->size()));
    } catch (...) { /* No C++ exception may unwind through Graphviz. */ }
    return 0;
}
struct GraphvizCall {
    std::lock_guard<std::mutex> lock{graphviz_mutex};
    std::string message;
    agusererrf previous;
    GVC_t *context = nullptr;
    Agraph_t *graph = nullptr;
    GraphvizCall() : previous(agseterrf(capture_graphviz)) { graphviz_message = &message; }
    ~GraphvizCall() {
        if (graph) {
            if (gvLayoutDone(graph)) gvFreeLayout(context, graph);
            agclose(graph);
        }
        if (context) gvFreeContext(context);
        graphviz_message = nullptr;
        agseterrf(previous);
    }
};
std::string number(double value) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(17) << value;
    return out.str();
}
void attribute(void *object, const char *name, const std::string &value) {
    // The legacy C API borrows mutable-typed strings without modifying them.
    if (agsafeset(object, const_cast<char *>(name), const_cast<char *>(value.c_str()),
                 const_cast<char *>("")) != 0)
        fail(-3, "layout", "", "cannot set Graphviz attribute");
}
void place(Snapshot &snapshot, const LayoutInput &input, const std::string &algorithm) {
    GraphvizCall call;
    call.context = gvContext();
    if (!call.context) fail(-4, "layout", "", "cannot create Graphviz context");
    char name[] = "diagram";
    call.graph = agopen(name, Agdirected, nullptr);
    if (!call.graph) fail(-4, "layout", "", "cannot create Graphviz graph");
    attribute(call.graph, "rankdir", "LR");
    attribute(call.graph, "nodesep", "0.5");
    attribute(call.graph, "ranksep", "0.75");
    attribute(call.graph, "splines", "none");
    const bool neato = algorithm == "neato";
    const bool pinned = std::any_of(input.nodes.begin(), input.nodes.end(), [](const Node &n) { return n.pinned; });
    snapshot.profile = neato ? (pinned ? "neato-KK" : "neato-major") : "dot";
    if (neato) {
        attribute(call.graph, "start", std::to_string(input.settings.seed));
        attribute(call.graph, "inputscale", "72");
        attribute(call.graph, "notranslate", "true");
        attribute(call.graph, "normalize", "false");
        attribute(call.graph, "overlap", pinned ? "true" : "false");
        // Graphviz 15 majorization centers/quantizes pinned coordinates. Select
        // the verified double-coordinate KK path explicitly for hard anchors;
        // no retry, coordinate fitting or individual-node clamp is performed.
        attribute(call.graph, "mode", pinned ? "KK" : "major");
        if (pinned) attribute(call.graph, "maxiter", "1000");
    }
    std::vector<Agnode_t *> nodes;
    for (std::size_t i = 0; i < snapshot.nodes.size(); ++i) {
        std::string id = "n" + std::to_string(i);
        auto *node = agnode(call.graph, id.data(), 1);
        if (!node) fail(-4, "layout", snapshot.nodes[i].id, "cannot create layout node");
        nodes.push_back(node);
        attribute(node, "shape", "box");
        attribute(node, "label", "");
        attribute(node, "fixedsize", "true");
        attribute(node, "width", number(snapshot.nodes[i].width / 72));
        attribute(node, "height", number(snapshot.nodes[i].height / 72));
        if (neato && (input.nodes[i].pinned || input.settings.use_previous)) {
            const auto point = input.nodes[i].pinned ? input.nodes[i].anchor : input.nodes[i].position;
            attribute(node, "pos", number(point.x + input.nodes[i].width / 2) + "," +
                      number(-point.y - input.nodes[i].height / 2) + (input.nodes[i].pinned ? "!" : ""));
            if (input.nodes[i].pinned) attribute(node, "pin", "true");
        }
    }
    for (std::size_t i = 0; i < snapshot.edges.size(); ++i) {
        const auto &edge = snapshot.edges[i];
        std::string id = "e" + std::to_string(i);
        auto *native_edge = agedge(call.graph, nodes[edge.source], nodes[edge.target], id.data(), 1);
        if (!native_edge)
            fail(-4, "layout", edge.id, "cannot create layout edge");
        if (neato) {
            const auto &a = input.nodes[edge.source], &b = input.nodes[edge.target];
            attribute(native_edge, "len", number((std::max(a.width, b.width) + std::max(a.height, b.height) + 96) / 72));
        }
    }
    if (gvLayout(call.context, call.graph, algorithm.c_str()) != 0)
        fail(-3, "layout", "", call.message.empty() ? "Graphviz layout failed" : call.message);
    if (!call.message.empty()) snapshot.diagnostic.message = call.message;
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        // This version-pinned private extraction never enters the public model ABI.
        const auto center = ND_coord(nodes[i]);
        auto &node = snapshot.nodes[i];
        node.position = {center.x - node.width / 2, -center.y - node.height / 2};
        if (!finite(node.position)) fail(-3, "layout", node.id, "non-finite node position");
    }
}

std::vector<std::size_t> blocked_frames(const Snapshot &snapshot, const Edge &edge) {
    std::vector<bool> traversable(snapshot.containers.size(), false);
    for (const std::size_t node : {edge.source, edge.target}) {
        auto parent = snapshot.nodes[node].parent;
        while (parent && !traversable[*parent]) {
            traversable[*parent] = true;
            parent = snapshot.containers[*parent].parent;
        }
    }
    std::vector<std::size_t> blocked;
    for (std::size_t i = 0; i < snapshot.containers.size(); ++i) {
        const auto parent = snapshot.containers[i].parent;
        // A blocked frame also covers all rectangles inside it, including their clearance.
        if (!traversable[i] && (!parent || traversable[*parent])) blocked.push_back(i);
    }
    return blocked;
}
template<typename Rectangle>
bool segment_hits(Point a, Point b, const Rectangle &box) {
    const double left = box.position.x - clearance;
    const double right = box.position.x + box.width + clearance;
    const double top = box.position.y - clearance;
    const double bottom = box.position.y + box.height + clearance;
    if (near(a.y, b.y))
        return a.y > top + geometry_epsilon && a.y < bottom - geometry_epsilon &&
               std::max(a.x, b.x) > left + geometry_epsilon && std::min(a.x, b.x) < right - geometry_epsilon;
    return a.x > left + geometry_epsilon && a.x < right - geometry_epsilon &&
           std::max(a.y, b.y) > top + geometry_epsilon && std::min(a.y, b.y) < bottom - geometry_epsilon;
}
void validate_route(const Snapshot &snapshot, const Edge &edge,
                    const std::vector<std::size_t> &blocked) {
    const auto &points = edge.points;
    if (points.size() < 2) fail(-3, "route", edge.id, "router returned no usable route");
    const Point source = port_position(snapshot.nodes[edge.source], edge.source_port);
    const Point target = port_position(snapshot.nodes[edge.target], edge.target_port);
    if (!near(points.front().x, source.x) || !near(points.front().y, source.y) ||
        !near(points.back().x, target.x) || !near(points.back().y, target.y))
        fail(-3, "route", edge.id, "route does not meet the named ports");
    const Point next = points[1], previous = points[points.size() - 2];
    const double source_out = next.x - source.x;
    const double target_out = previous.x - target.x; // Reverse at the target.
    if (!near(next.y, source.y) || !near(previous.y, target.y) ||
        (edge.source_port == "east" ? source_out <= geometry_epsilon : source_out >= -geometry_epsilon) ||
        (edge.target_port == "east" ? target_out <= geometry_epsilon : target_out >= -geometry_epsilon))
        fail(-3, "route", edge.id, "route violates the port direction");
    for (std::size_t i = 0; i < points.size(); ++i) {
        if (!finite(points[i])) fail(-3, "route", edge.id, "non-finite route point");
        if (i == 0) continue;
        if (!near(points[i - 1].x, points[i].x) && !near(points[i - 1].y, points[i].y))
            fail(-3, "route", edge.id, "non-orthogonal route segment");
        for (const std::size_t frame : blocked) {
            const auto &container = snapshot.containers[frame];
            if (segment_hits(points[i - 1], points[i], container))
                fail(-3, "route", edge.id, "route violates clearance at container " + container.id);
        }
        for (std::size_t n = 0; n < snapshot.nodes.size(); ++n) {
            if ((n == edge.source && i == 1) || (n == edge.target && i + 1 == points.size())) continue;
            if (segment_hits(points[i - 1], points[i], snapshot.nodes[n]))
                fail(-3, "route", edge.id, "route violates clearance at node " + snapshot.nodes[n].id);
        }
    }
}
void route_group(Snapshot &snapshot, const std::vector<std::size_t> &blocked,
                 const std::vector<std::size_t> &edges) {
    constexpr unsigned first_frame_id = 129;
    Avoid::Router router(Avoid::OrthogonalRouting);
    router.setRoutingParameter(Avoid::shapeBufferDistance, clearance);
    const auto add_shape = [&](Point position, double width, double height, unsigned id) {
        Avoid::Rectangle rectangle(Avoid::Point(position.x, position.y),
                                   Avoid::Point(position.x + width, position.y + height));
        return new Avoid::ShapeRef(&router, rectangle, id); // Router owns shapes, pins and connectors.
    };
    std::vector<Avoid::ShapeRef *> shapes(snapshot.nodes.size());
    for (std::size_t i = 0; i < snapshot.nodes.size(); ++i) {
        const auto &node = snapshot.nodes[i];
        if (std::any_of(blocked.begin(), blocked.end(), [&](std::size_t frame) {
            return is_ancestor(snapshot.containers, frame, node.parent);
        })) continue;
        auto *shape = add_shape(node.position, node.width, node.height, static_cast<unsigned>(i + 1));
        shapes[i] = shape;
        auto *west = new Avoid::ShapeConnectionPin(shape, 1, 0, 0.5, true, 0, Avoid::ConnDirLeft);
        west->setExclusive(false);
        auto *east = new Avoid::ShapeConnectionPin(shape, 2, 1, 0.5, true, 0, Avoid::ConnDirRight);
        east->setExclusive(false);
    }
    for (const std::size_t frame : blocked) {
        const auto &container = snapshot.containers[frame];
        add_shape(container.position, container.width, container.height,
                  first_frame_id + static_cast<unsigned>(frame));
    }
    std::vector<Avoid::ConnRef *> connectors;
    for (const std::size_t index : edges) {
        const auto &edge = snapshot.edges[index];
        auto *connector = new Avoid::ConnRef(&router,
            first_frame_id + static_cast<unsigned>(snapshot.containers.size() + index));
        connector->setRoutingType(Avoid::ConnType_Orthogonal);
        connector->setEndpoints(Avoid::ConnEnd(shapes[edge.source], edge.source_port == "west" ? 1 : 2),
                                Avoid::ConnEnd(shapes[edge.target], edge.target_port == "west" ? 1 : 2));
        connectors.push_back(connector);
    }
    router.processTransaction();
    for (std::size_t i = 0; i < connectors.size(); ++i) {
        const auto &polyline = connectors[i]->displayRoute();
        auto &edge = snapshot.edges[edges[i]];
        auto &points = edge.points;
        for (const auto &point : polyline.ps) {
            Point p{point.x, point.y};
            if (points.empty() || !near(points.back().x, p.x) || !near(points.back().y, p.y))
                points.push_back(p);
        }
        validate_route(snapshot, edge, blocked);
    }
}
void route(Snapshot &snapshot) {
    // Endpoints sharing the same obstacle set can be routed in one transaction.
    std::map<std::vector<std::size_t>, std::vector<std::size_t>> groups;
    for (std::size_t i = 0; i < snapshot.edges.size(); ++i)
        groups[blocked_frames(snapshot, snapshot.edges[i])].push_back(i);
    for (const auto &[blocked, edges] : groups) route_group(snapshot, blocked, edges);
}
std::string xml(const std::string &text) {
    std::string result;
    for (char ch : text) {
        switch (ch) {
        case '&': result += "&amp;"; break;
        case '<': result += "&lt;"; break;
        case '>': result += "&gt;"; break;
        case '"': result += "&quot;"; break;
        case '\'': result += "&apos;"; break;
        case '\n': result += "&#10;"; break;
        case '\r': result += "&#13;"; break;
        case '\t': result += "&#9;"; break;
        default: result += ch;
        }
    }
    return result;
}
std::string json(const std::string &text) {
    const char hex[] = "0123456789abcdef";
    std::string result = "\"";
    for (unsigned char ch : text) {
        if (ch == '"' || ch == '\\') { result += '\\'; result += static_cast<char>(ch); }
        else if (ch < 32) { result += "\\u00"; result += hex[ch >> 4]; result += hex[ch & 15]; }
        else result += static_cast<char>(ch);
    }
    return result + '"';
}
std::string_view connector_style_name(ConnectorStyle style) {
    for (const auto &[name, value] : connector_styles)
        if (value == style) return name;
    throw std::logic_error("invalid connector style");
}
void serialize_membership(std::ostream &geometry, const std::vector<Container> &containers,
                          std::optional<std::size_t> parent, Point local) {
    geometry << ",\"parent\":";
    if (parent) {
        const auto &frame = containers[*parent];
        geometry << json(frame.id);
        local.x -= frame.position.x;
        local.y -= frame.position.y;
    } else geometry << "null";
    geometry << ",\"local\":[" << local.x << ',' << local.y << ']';
}
void draw_frame(std::ostream &svg, const Container &frame, std::size_t index) {
    const auto label = xml(frame.label);
    svg << "<g id=\"c" << index << "\" data-id=\"" << xml(frame.id)
        << "\"><title>" << label << "</title><rect x=\"" << frame.position.x
        << "\" y=\"" << frame.position.y << "\" width=\"" << frame.width << "\" height=\"" << frame.height
        << "\" fill=\"#f1f5f9\" stroke=\"#64748b\"/>"
        << "<svg x=\"" << frame.position.x << "\" y=\"" << frame.position.y << "\" width=\"" << frame.width
        << "\" height=\"" << container_title_height << "\" overflow=\"hidden\">"
        << "<text x=\"" << frame.width / 2 << "\" y=\"" << container_title_height / 2
        << "\" text-anchor=\"middle\" dominant-baseline=\"middle\" font-family=\"sans-serif\""
        << " font-size=\"12\" fill=\"#0f172a\">" << label << "</text></svg></g>\n";
}
void serialize(Snapshot &snapshot, ConnectorStyle style, const std::optional<Preference> &preference) {
    double left = std::numeric_limits<double>::infinity(), top = left;
    double right = -left, bottom = -left;
    auto bounds = [&](Point p) {
        left = std::min(left, p.x); top = std::min(top, p.y);
        right = std::max(right, p.x); bottom = std::max(bottom, p.y);
    };
    for (const auto &frame : snapshot.containers) {
        bounds(frame.position);
        bounds({frame.position.x + frame.width, frame.position.y + frame.height});
    }
    for (const auto &node : snapshot.nodes) {
        bounds(node.position);
        bounds({node.position.x + node.width, node.position.y + node.height});
    }
    std::vector<std::vector<PathCommand>> paths;
    paths.reserve(snapshot.edges.size());
    for (const auto &edge : snapshot.edges) {
        for (Point p : edge.points) bounds(p);
        const auto &path = paths.emplace_back(connector_path(snapshot, edge, style, blocked_frames(snapshot, edge)));
        for (const auto &command : path) {
            bounds(command.end);
            // The control polygon contains the full Bézier segment.
            if (command.op == 'C') {
                bounds(command.control1);
                bounds(command.control2);
            }
        }
    }
    left -= 16; top -= 16; right += 16; bottom += 16;
    std::ostringstream svg, geometry;
    svg.imbue(std::locale::classic()); geometry.imbue(std::locale::classic());
    svg << std::setprecision(17); geometry << std::setprecision(17);
    svg << "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"" << left << ' ' << top
        << ' ' << right - left << ' ' << bottom - top << "\" width=\"" << right - left
        << "pt\" height=\"" << bottom - top << "pt\">\n"
        << "<defs><marker id=\"arrow\" viewBox=\"0 0 8 8\" refX=\"8\" refY=\"4\" "
        << "markerWidth=\"8\" markerHeight=\"8\" markerUnits=\"userSpaceOnUse\" orient=\"auto\">"
        << "<path d=\"M0 0 L8 4 L0 8 Z\" fill=\"#475569\"/></marker></defs>\n";
    geometry << "{\"version\":1,\"units\":\"pt\",\"orientation\":\"x-right-y-down\",\"connector_style\":\""
             << connector_style_name(style) << "\",\"bounds\":["
             << left << ',' << top << ',' << right - left << ',' << bottom - top << ']';
    const bool has_containers = !snapshot.containers.empty();
    if (has_containers) {
        std::vector<bool> drawn(snapshot.containers.size(), false);
        std::vector<std::size_t> ancestors;
        geometry << ",\"containers\":[";
        for (std::size_t i = 0; i < snapshot.containers.size(); ++i) {
            const auto &frame = snapshot.containers[i];
            if (i) geometry << ',';
            geometry << "{\"id\":" << json(frame.id) << ",\"label\":" << json(frame.label)
                     << ",\"x\":" << frame.position.x << ",\"y\":" << frame.position.y
                     << ",\"width\":" << frame.width << ",\"height\":" << frame.height
                     << ",\"padding\":" << frame.padding;
            serialize_membership(geometry, snapshot.containers, frame.parent, frame.position);
            geometry << '}';
            // Paint ancestors first even when a nested child was declared before its parent.
            for (std::optional<std::size_t> next = i; next && !drawn[*next]; next = snapshot.containers[*next].parent) {
                ancestors.push_back(*next);
                drawn[*next] = true;
            }
            while (!ancestors.empty()) {
                const auto index = ancestors.back();
                ancestors.pop_back();
                draw_frame(svg, snapshot.containers[index], index);
            }
        }
        geometry << ']';
    }
    geometry << ",\"nodes\":[";
    for (std::size_t i = 0; i < snapshot.edges.size(); ++i) {
        const auto &edge = snapshot.edges[i];
        svg << "<path id=\"e" << i << "\" data-id=\"" << xml(edge.id)
            << "\" fill=\"none\" stroke=\"#475569\" stroke-width=\"1.5\" marker-end=\"url(#arrow)\" d=\"";
        for (const auto &command : paths[i]) {
            if (command.op != 'M') svg << ' ';
            svg << command.op;
            if (command.op == 'C')
                svg << command.control1.x << ' ' << command.control1.y << ' '
                    << command.control2.x << ' ' << command.control2.y << ' ';
            svg << command.end.x << ' ' << command.end.y;
        }
        svg << "\"/>\n";
    }
    for (std::size_t i = 0; i < snapshot.nodes.size(); ++i) {
        const auto &node = snapshot.nodes[i];
        if (i) geometry << ',';
        geometry << "{\"id\":" << json(node.id) << ",\"label\":" << json(node.label)
                 << ",\"x\":" << node.position.x << ",\"y\":" << node.position.y
                 << ",\"width\":" << node.width << ",\"height\":" << node.height
                 << ",\"pinned\":" << (node.pinned ? "true" : "false") << ",\"pin\":["
                 << (node.pinned ? node.anchor.x : 0) << ',' << (node.pinned ? node.anchor.y : 0) << "],\"ports\":{";
        for (int p = 0; p < 2; ++p) {
            const auto name = p == 0 ? "west" : "east";
            const auto point = port_position(node, name);
            if (p) geometry << ',';
            geometry << json(name) << ":[" << point.x << ',' << point.y << ']';
        }
        geometry << '}';
        if (has_containers) serialize_membership(geometry, snapshot.containers, node.parent, node.position);
        geometry << '}';
        svg << "<g id=\"n" << i << "\" data-id=\"" << xml(node.id) << "\"><rect x=\""
            << node.position.x << "\" y=\"" << node.position.y << "\" width=\"" << node.width
            << "\" height=\"" << node.height << "\" fill=\"#eff6ff\" stroke=\"#2563eb\"/>"
            << "<text x=\"" << node.position.x + node.width / 2 << "\" y=\""
            << node.position.y + node.height / 2 << "\" text-anchor=\"middle\" dominant-baseline=\"middle\" "
            << "font-family=\"sans-serif\" font-size=\"12\" fill=\"#0f172a\">" << xml(node.label) << "</text></g>\n";
    }
    geometry << "],\"edges\":[";
    for (std::size_t i = 0; i < snapshot.edges.size(); ++i) {
        const auto &edge = snapshot.edges[i];
        if (i) geometry << ',';
        geometry << "{\"id\":" << json(edge.id) << ",\"source\":" << json(snapshot.nodes[edge.source].id)
                 << ",\"source_port\":" << json(edge.source_port) << ",\"target\":"
                 << json(snapshot.nodes[edge.target].id) << ",\"target_port\":" << json(edge.target_port) << ",\"points\":[";
        for (std::size_t p = 0; p < edge.points.size(); ++p) {
            if (p) geometry << ',';
            geometry << '[' << edge.points[p].x << ',' << edge.points[p].y << ']';
        }
        geometry << "],\"path\":[";
        for (std::size_t p = 0; p < paths[i].size(); ++p) {
            if (p) geometry << ',';
            const auto &command = paths[i][p];
            geometry << "[\"" << command.op << "\",";
            if (command.op == 'C')
                geometry << command.control1.x << ',' << command.control1.y << ','
                         << command.control2.x << ',' << command.control2.y << ',';
            geometry << command.end.x << ',' << command.end.y << ']';
        }
        geometry << "]}";
    }
    double route_length = 0, movement = 0;
    std::size_t bends = 0;
    for (const auto &edge : snapshot.edges) {
        bool previous_vertical = false;
        for (std::size_t i = 1; i < edge.points.size(); ++i) {
            const auto a = edge.points[i - 1], b = edge.points[i];
            const bool vertical = near(a.x, b.x);
            route_length += std::abs(a.x - b.x) + std::abs(a.y - b.y);
            if (i > 1 && vertical != previous_vertical) ++bends;
            previous_vertical = vertical;
        }
    }
    const auto &input = *snapshot.input;
    if (input.has_previous)
        for (std::size_t i = 0; i < snapshot.nodes.size(); ++i)
            movement += std::hypot(snapshot.nodes[i].position.x - input.nodes[i].position.x,
                                   snapshot.nodes[i].position.y - input.nodes[i].position.y);
    geometry << "],\"constraints\":[";
    for (std::size_t i = 0; i < input.constraints.size(); ++i) {
        const auto &relation = input.constraints[i];
        if (i) geometry << ',';
        geometry << "{\"id\":" << json(relation.id) << ",\"kind\":\"above\",\"upper\":"
                 << json(snapshot.nodes[relation.upper].id) << ",\"lower\":" << json(snapshot.nodes[relation.lower].id)
                 << ",\"gap\":" << relation.gap << '}';
    }
    geometry << "],\"layout\":{\"algorithm\":" << json(snapshot.algorithm) << ",\"profile\":" << json(snapshot.profile)
             << ",\"capabilities\":" << snapshot.capabilities << ",\"seed\":" << input.settings.seed
             << ",\"seed_used\":" << ((snapshot.capabilities & 8) ? "true" : "false")
             << ",\"use_previous\":" << (input.settings.use_previous ? "true" : "false")
             << ",\"document_id\":" << json(document_id(input)) << ",\"revision\":" << input.revision;
    if (preference) {
        const auto index = find_node(snapshot.nodes, preference->node, preferred_position_name);
        const auto point = snapshot.nodes[index].position;
        geometry << ",\"preference\":{\"node\":" << json(preference->node)
                 << ",\"target\":[" << preference->target.x << ',' << preference->target.y << ']'
                 << ",\"weight\":" << preference->weight << ",\"residual\":"
                 << std::hypot(preference->target.x - point.x, preference->target.y - point.y) << '}';
    }
    geometry << ",\"metrics\":{\"bounds_area\":" << (right - left) * (bottom - top)
             << ",\"route_length\":" << route_length << ",\"bend_count\":" << bends
             << ",\"movement_available\":" << (input.has_previous ? "true" : "false")
             << ",\"movement_sum\":" << movement << "}}}";
    svg << "</svg>\n";
    snapshot.geometry = geometry.str(); snapshot.svg = svg.str();
}
} // namespace

Error::Error(Diagnostic value) : std::runtime_error(value.message), diagnostic(std::move(value)) {}
Document::Document() : identity(std::make_shared<Identity>(Identity{next_identity.fetch_add(1)})) {}
std::string document_id(const LayoutInput &input) { return "diagram-" + std::to_string(input.identity->number); }
bool is_ancestor(const std::vector<Container> &containers, std::size_t ancestor,
                 std::optional<std::size_t> parent) {
    for (; parent; parent = containers[*parent].parent)
        if (*parent == ancestor) return true;
    return false;
}

bool valid_text(const std::string &text, std::size_t limit, bool single_line) {
    if (text.size() > limit) return false;
    for (std::size_t i = 0; i < text.size();) {
        const auto first = static_cast<unsigned char>(text[i++]);
        unsigned code = first, remaining = 0, minimum = 0;
        if (first >= 0xc2 && first <= 0xdf) { code = first & 31; remaining = 1; minimum = 0x80; }
        else if (first >= 0xe0 && first <= 0xef) { code = first & 15; remaining = 2; minimum = 0x800; }
        else if (first >= 0xf0 && first <= 0xf4) { code = first & 7; remaining = 3; minimum = 0x10000; }
        else if (first >= 0x80) return false;
        if (remaining > text.size() - i) return false;
        while (remaining--) {
            const auto next = static_cast<unsigned char>(text[i++]);
            if ((next & 0xc0) != 0x80) return false;
            code = (code << 6) | (next & 63);
        }
        if (code < minimum || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff) ||
            code == 0xfffe || code == 0xffff || (code < 32 && code != 9 && code != 10 && code != 13) ||
            (single_line && (code == 10 || code == 13))) return false;
    }
    return true;
}
void Document::add_node(std::string id, std::string label, double width, double height) {
    require_open(*this, "add_node");
    if (id.empty() || !valid_text(id, 256, false)) fail(-1, "add_node", "", "invalid node ID");
    if (!valid_text(label, 4096, true)) fail(-1, "add_node", id, "invalid single-line UTF-8 label");
    if (!std::isfinite(width) || !std::isfinite(height) || width <= 0 || height <= 0 || width > 100000 || height > 100000)
        fail(-1, "add_node", id, "dimensions must be finite and in (0,100000]");
    if (nodes.size() == 128) fail(-1, "add_node", id, "node limit is 128");
    if (object_index(nodes, id) || object_index(containers, id))
        fail(-1, "add_node", id, "duplicate node or container ID");
    advance_revision(*this);
    nodes.push_back({std::move(id), std::move(label), width, height, {}, false, {}, {}});
    has_positions = false;
}
void Document::add_container(std::string id, std::string label, double padding) {
    constexpr auto operation = "add_container";
    require_open(*this, operation);
    if (id.empty() || !valid_text(id, 256, false)) fail(-1, operation, "", "invalid container ID");
    if (!valid_text(label, 4096, true)) fail(-1, operation, id, "invalid single-line UTF-8 label");
    if (!std::isfinite(padding) || padding < 0)
        fail(-1, operation, id, "padding must be finite and nonnegative");
    if (object_index(containers, id) || object_index(nodes, id))
        fail(-1, operation, id, "duplicate node or container ID");
    advance_revision(*this);
    containers.push_back({std::move(id), std::move(label), padding, {}, {}});
}
void Document::set_parent(const std::string &child, const std::string &parent_id) {
    constexpr auto operation = "set_parent";
    require_open(*this, operation);
    const auto frame = object_index(containers, child);
    const auto node = object_index(nodes, child);
    if (!frame && !node)
        fail(-1, operation, valid_text(child, 256, false) ? child : "", "unknown child ID");
    const auto parent = parent_id.empty() ? std::nullopt : object_index(containers, parent_id);
    if (!parent_id.empty() && !parent)
        fail(-1, operation, valid_text(parent_id, 256, false) ? parent_id : "", "unknown parent container ID");
    if (frame && is_ancestor(containers, *frame, parent))
        fail(-1, operation, child, "container membership would create a cycle");
    auto &current_parent = frame ? containers[*frame].parent : nodes[*node].parent;
    if (current_parent == parent) return;
    // Membership can be assembled before fitting frames around the working positions.
    advance_revision(*this);
    current_parent = parent;
}
void Document::add_edge(std::string id, std::string source, std::string source_port,
                        std::string target, std::string target_port) {
    require_open(*this, "add_edge");
    if (id.empty() || !valid_text(id, 256, false)) fail(-1, "add_edge", "", "invalid edge ID");
    if (edges.size() == 256) fail(-1, "add_edge", id, "edge limit is 256");
    for (const auto &edge : edges) if (edge.id == id) fail(-1, "add_edge", id, "duplicate edge ID");
    if (!valid_text(source, 256, false) || !valid_text(target, 256, false)) fail(-1, "add_edge", id, "invalid endpoint ID");
    if (!port_name(source_port) || !port_name(target_port)) fail(-1, "add_edge", id, "unknown port (use west or east)");
    const auto source_index = node_index(*this, source), target_index = node_index(*this, target);
    if (source_index == target_index) fail(-1, "add_edge", id, "self-edges are not supported in this slice");
    advance_revision(*this);
    edges.push_back({std::move(id), std::move(source_port), std::move(target_port), source_index, target_index, {}});
}
void Document::close() {
    closed = true; has_positions = false;
    nodes.clear(); containers.clear(); edges.clear(); constraints_.clear();
}
void Document::move(const std::string &id, Point delta) {
    constexpr auto operation = "move";
    require_open(*this, operation);
    if (!has_positions) fail(-5, operation, id, "complete working positions are unavailable");
    if (!std::isfinite(delta.x) || !std::isfinite(delta.y)) fail(-1, operation, id, "non-finite delta");
    const auto frame = object_index(containers, id);
    const auto index = frame ? no_index : find_node(nodes, id, operation);
    if (delta.x == 0 && delta.y == 0) return;

    auto next_nodes = nodes;
    const auto translate = [&](Node &node) {
        node.position.x += delta.x;
        node.position.y += delta.y;
    };
    if (frame) {
        bool moved = false;
        for (auto &node : next_nodes) {
            if (!is_ancestor(containers, *frame, node.parent)) continue;
            if (node.pinned) fail(-1, operation, id, "container has pinned descendant " + node.id);
            translate(node);
            moved = true;
        }
        if (!moved) fail(-5, operation, id, "container has no positioned descendants");
    } else {
        auto &node = next_nodes[index];
        translate(node);
        if (node.pinned) {
            node.anchor = node.position;
            for (std::size_t i = 0; i < nodes.size(); ++i)
                if (i != index && nodes[i].pinned && overlaps(node, node.anchor, nodes[i], nodes[i].anchor))
                    fail(-1, operation, id, "moved anchor overlaps pinned node " + nodes[i].id);
        }
    }
    validate_nodes(next_nodes, false, operation); // Other pending anchors are enforced by reflow.
    auto next_containers = containers;
    fit_containers(next_nodes, next_containers, false, operation);
    advance_revision(*this);
    nodes.swap(next_nodes);
}
void Document::pin(const std::string &id, Point anchor) {
    require_open(*this, "pin");
    const auto index = find_node(nodes, id, "pin");
    if (!bounded(anchor)) fail(-1, "pin", id, "invalid or out-of-range anchor");
    if (nodes[index].pinned && nodes[index].anchor.x == anchor.x && nodes[index].anchor.y == anchor.y) return;
    for (std::size_t i = 0; i < nodes.size(); ++i)
        if (i != index && nodes[i].pinned && overlaps(nodes[index], anchor, nodes[i], nodes[i].anchor))
            fail(-1, "pin", id, "pin rectangle overlaps pinned node " + nodes[i].id);
    nodes[index].pinned = true; nodes[index].anchor = anchor;
    advance_revision(*this);
}
void Document::unpin(const std::string &id) {
    require_open(*this, "unpin");
    auto &node = nodes[find_node(nodes, id, "unpin")];
    if (node.pinned) { node.pinned = false; advance_revision(*this); }
}
void Document::add_above(std::string id, std::string upper, std::string lower, double gap) {
    constexpr auto operation = "add_above";
    require_open(*this, operation);
    if (id.empty() || !valid_text(id, 256, false)) fail(-1, operation, "", "invalid constraint ID");
    if (!std::isfinite(gap) || gap < 0) fail(-1, operation, id, "gap must be finite and nonnegative");
    if (constraints_.size() == 256) fail(-1, operation, id, "constraint limit is 256");
    for (const auto &relation : constraints_)
        if (relation.id == id) fail(-1, operation, id, "duplicate constraint ID");
    const auto upper_index = find_node(nodes, upper, operation), lower_index = find_node(nodes, lower, operation);
    if (upper_index == lower_index) fail(-1, operation, id, "above requires two distinct nodes");
    advance_revision(*this);
    constraints_.push_back({std::move(id), upper_index, lower_index, gap});
}
void Document::remove_constraint(const std::string &id) {
    constexpr auto operation = "remove_constraint";
    require_open(*this, operation);
    if (id.empty() || !valid_text(id, 256, false)) fail(-1, operation, "", "invalid constraint ID");
    const auto found = std::find_if(constraints_.begin(), constraints_.end(),
        [&](const AboveConstraint &relation) { return relation.id == id; });
    if (found == constraints_.end()) fail(-1, operation, id, "unknown constraint ID");
    advance_revision(*this);
    constraints_.erase(found);
}
void Document::set_connector_style(std::string_view style) {
    require_open(*this, "set_connector_style");
    for (const auto &[name, value] : connector_styles) {
        if (style == name) {
            connector_style_ = value;
            return;
        }
    }
    fail(-1, "set_connector_style", "", "unknown connector style (use square, rounded or flowing)");
}
std::shared_ptr<const LayoutInput> Document::capture(Settings settings) const {
    require_open(*this, "capture");
    if (settings.seed < 1 || settings.seed > 2147483647) fail(-1, "capture", "", "seed is outside 1..2147483647");
    auto input = std::make_shared<LayoutInput>();
    input->identity = identity; input->revision = revision; input->settings = settings;
    input->has_previous = has_positions; input->nodes = nodes; input->edges = edges;
    input->containers = containers;
    input->constraints = constraints_;
    input->has_cycles = cyclic(nodes, edges);
    return input;
}
void Document::commit_edit(Document &candidate) noexcept {
    nodes.swap(candidate.nodes); containers.swap(candidate.containers); edges.swap(candidate.edges);
    constraints_.swap(candidate.constraints_);
    revision = candidate.revision; has_positions = candidate.has_positions;
}
void Document::commit_result(std::shared_ptr<const Snapshot> result) noexcept {
    for (std::size_t i = 0; i < nodes.size(); ++i) nodes[i].position = result->nodes[i].position;
    has_positions = true; last_result = std::move(result);
}
Positions::Positions(std::shared_ptr<const LayoutInput> source, std::string name, int flags)
    : input(std::move(source)), algorithm(std::move(name)), profile(algorithm), capabilities(flags),
      points(input->nodes.size()), assigned(input->nodes.size(), false) {
    if (algorithm.empty() || !valid_text(algorithm, 256, false) || flags < 0 || flags > 15)
        diagnostic = {-1, "positions", "", "invalid algorithm name or capability mask"};
}
void Positions::set(const std::string &id, Point point) {
    if (diagnostic.code) return;
    try {
        const auto index = find_node(input->nodes, id, "positions.set");
        if (assigned[index]) fail(-1, "positions.set", id, "duplicate candidate node ID");
        if (!bounded(point)) fail(-1, "positions.set", id, "invalid or out-of-range position");
        points[index] = point; assigned[index] = true;
    } catch (const Error &error) { diagnostic = error.diagnostic; }
}
void Positions::reject(std::string id, std::string message) {
    if (diagnostic.code) return;
    if (!valid_text(id, 256, false) || !valid_text(message, 4096, false))
        diagnostic = {-1, "position", "", "invalid rejection diagnostic"};
    else diagnostic = {-6, "position", std::move(id), std::move(message)};
}
std::shared_ptr<Positions> position(std::shared_ptr<const LayoutInput> input, const std::string &algorithm) {
    const int flags = algorithm == "neato" ? 15 : 1;
    auto candidate = std::make_shared<Positions>(input, algorithm, flags);
    try {
        if (input->nodes.empty()) fail(-1, "position", "", "document has no nodes");
        check_capabilities(*input, flags);
        Snapshot temporary; temporary.nodes = input->nodes; temporary.edges = input->edges;
        place(temporary, *input, algorithm);
        candidate->profile = std::move(temporary.profile);
        for (std::size_t i = 0; i < temporary.nodes.size(); ++i) {
            candidate->points[i] = temporary.nodes[i].position; candidate->assigned[i] = true;
        }
        candidate->diagnostic = std::move(temporary.diagnostic);
    } catch (const Error &error) { candidate->diagnostic = error.diagnostic; }
    return candidate;
}
void validate_preference(const Preference &preference) {
    if (preference.node.empty() || !valid_text(preference.node, 256, false))
        fail(-1, preferred_position_name, "", "invalid preference node ID");
    if (!bounded(preference.target))
        fail(-1, preferred_position_name, preference.node, "invalid or out-of-range preference target");
    if (!std::isfinite(preference.weight) || preference.weight < 0)
        fail(-1, preferred_position_name, preference.node, "preference weight must be finite and nonnegative");
}
std::shared_ptr<Positions> preferred_position(std::shared_ptr<const LayoutInput> input,
                                              const Preference &preference) {
    auto candidate = std::make_shared<Positions>(input, preferred_position_name, preferred_position_capabilities);
    try {
        validate_preference(preference);
        if (!input->has_previous)
            fail(-5, preferred_position_name, "", "previous positions are unavailable");
        if (!input->settings.use_previous)
            fail(-6, preferred_position_name, "", "positioner requires previous positions to be enabled");
        const auto selected = find_node(input->nodes, preference.node, preferred_position_name);
        for (std::size_t i = 0; i < input->nodes.size(); ++i)
            candidate->points[i] = input->nodes[i].position;

        const auto component = AboveRelations(*input).solve(candidate->points, preferred_position_name, selected);
        auto baseline = input->nodes;
        for (std::size_t i = 0; i < baseline.size(); ++i) baseline[i].position = candidate->points[i];
        validate_nodes(baseline, true, preferred_position_name, input.get());
        apply_preference(baseline, component, selected, preference, candidate->points);
        std::fill(candidate->assigned.begin(), candidate->assigned.end(), true);
        candidate->preference_ = preference;
    } catch (const Error &error) { candidate->diagnostic = error.diagnostic; }
    return candidate;
}
namespace {
std::shared_ptr<const Snapshot> finish_result(const Document &document,
    std::shared_ptr<const LayoutInput> input, const Positions &positions, const char *operation) {
    require_open(document, operation);
    if (document.identity != input->identity || document.revision != input->revision || positions.input != input)
        fail(-7, operation, "", "stale, foreign or incompatible positioning input");
    if (positions.diagnostic.code) throw Error(positions.diagnostic);
    if (input->nodes.empty()) fail(-1, operation, "", "document has no nodes");
    if (positions.points.size() != input->nodes.size() || positions.assigned.size() != input->nodes.size())
        fail(-1, operation, "", "candidate has incompatible position arrays");
    check_capabilities(*input, positions.capabilities);
    auto result = std::make_shared<Snapshot>();
    result->nodes = input->nodes; result->containers = input->containers;
    result->edges = input->edges; result->input = input;
    result->algorithm = positions.algorithm; result->profile = positions.profile;
    result->capabilities = positions.capabilities;
    for (std::size_t i = 0; i < result->nodes.size(); ++i) {
        if (!positions.assigned[i]) fail(-1, operation, result->nodes[i].id, "candidate omits a node");
        result->nodes[i].position = positions.points[i];
    }
    validate_nodes(result->nodes, true, operation, input.get());
    if (!input->constraints.empty()) AboveRelations(*input).validate(result->nodes, operation);
    fit_containers(result->nodes, result->containers, true, operation);
    result->diagnostic = positions.diagnostic;
    route(*result);
    serialize(*result, document.connector_style(), positions.preference());
    result->diagnostic.operation = operation;
    return result;
}
} // namespace

std::shared_ptr<const Snapshot> finish(const Document &document,
    std::shared_ptr<const LayoutInput> input, const Positions &positions) {
    return finish_result(document, std::move(input), positions, "reflow");
}
std::shared_ptr<const Snapshot> layout(const Document &document) {
    require_open(document, "layout");
    if (document.nodes.empty()) fail(-1, "layout", "", "document has no nodes");
    auto fresh = std::make_shared<LayoutInput>(*document.capture(Settings{}));
    fresh->has_previous = false; // Preserve the fresh/no-argument layout contract.
    return finish(document, fresh, *position(fresh, "dot"));
}
std::shared_ptr<const Snapshot> reroute(const Document &document) {
    require_open(document, "reroute");
    if (!document.has_positions) fail(-5, "reroute", "", "complete working positions are unavailable");
    auto input = document.capture({1, true});
    Positions candidate(input, "reroute", 7);
    for (std::size_t i = 0; i < input->nodes.size(); ++i) {
        candidate.points[i] = input->nodes[i].position; candidate.assigned[i] = true;
    }
    return finish_result(document, input, candidate, "reroute");
}
std::shared_ptr<const Snapshot> refine(const Document &document) {
    require_open(document, "refine");
    if (!document.has_positions) fail(-5, "refine", "", "complete working positions are unavailable");
    auto input = document.capture({1, true});
    Positions candidate(input, "refine", 7);
    for (std::size_t i = 0; i < input->nodes.size(); ++i) {
        candidate.points[i] = input->nodes[i].position; candidate.assigned[i] = true;
    }
    AboveRelations(*input).solve(candidate.points, "refine");
    return finish_result(document, input, candidate, "refine");
}
std::shared_ptr<const Snapshot> failed_result(Diagnostic diagnostic) {
    auto result = std::make_shared<Snapshot>();
    result->diagnostic = std::move(diagnostic);
    return result;
}
} // namespace diagram
