/* cREXX License (MIT). Graphviz placement and libavoid routing adapters. */
#include "diagram_engine.hpp"
#include "diagram_text_metrics.hpp"
#include "diagram_refinement.hpp"
#include "connector_path.hpp"
#include <cgraph.h>
#include <gvc.h>
#include <libavoid/libavoid.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <iomanip>
#include <iterator>
#include <limits>
#include <locale>
#include <map>
#include <mutex>
#include <sstream>
#include <utility>

namespace diagram {
namespace {
constexpr double container_title_height = 20;
constexpr double connector_stroke_width = 1.5;
constexpr double arrow_extent = 10; // Contains either rotated marker and its stroke.
constexpr double span_label_size = 12;
constexpr double span_label_lift = 6;
constexpr double span_label_halo = 3;
constexpr double dot_rank_separation = 54;
constexpr double span_stroke_width_limit = 1000;
constexpr double edge_clearance_limit = 512;
constexpr double box_stroke_width = 1;
constexpr std::size_t span_limit = 256;
constexpr std::size_t anchored_box_limit = 256;
constexpr std::size_t no_index = std::numeric_limits<std::size_t>::max();
constexpr std::pair<std::string_view, ConnectorStyle> connector_styles[] = {
    {"square", ConnectorStyle::Square},
    {"rounded", ConnectorStyle::Rounded},
    {"flowing", ConnectorStyle::Flowing},
};
constexpr std::array<std::string_view, 4> edge_style_names{"default", "accent", "muted", "warning"};
constexpr std::size_t edge_style_index(EdgeStyle style) noexcept {
    return static_cast<std::size_t>(style);
}
std::string_view edge_style_name(EdgeStyle style) {
    return edge_style_names[edge_style_index(style)];
}
const std::string &edge_stroke(const Theme &theme, EdgeStyle style) {
    return style == EdgeStyle::Default ? theme.connector : theme.edge_colours[edge_style_index(style) - 1];
}
constexpr std::pair<std::string_view, SpanStyle> span_styles[] = {
    {"straight", SpanStyle::Straight},
    {"elbow", SpanStyle::Elbow},
    {"curved", SpanStyle::Curved},
};
struct SpacingPreset {
    std::string_view name;
    ConnectorSpacing mode;
    double ideal_distance;
};
constexpr SpacingPreset connector_spacing_presets[] = {
    {"compact", ConnectorSpacing::Compact, 4.0},
    {"adaptive", ConnectorSpacing::Adaptive, 12.0},
};
constexpr std::pair<std::string_view, PortSide> port_sides[] = {
    {"west", PortSide::West}, {"east", PortSide::East},
    {"north", PortSide::North}, {"south", PortSide::South},
};
struct ArrowMarker {
    ArrowHead head;
    std::string_view name, id;
};
constexpr ArrowMarker arrow_markers[] = {
    {ArrowHead::None, "none", ""},
    {ArrowHead::Filled, "filled", "arrow"},
    {ArrowHead::Open, "open", "arrow-open"},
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
ArrowHead parse_arrow_head(std::string_view name, const char *operation, const std::string &id) {
    for (const auto &marker : arrow_markers)
        if (name == marker.name) return marker.head;
    fail(-1, operation, id, "unknown arrowhead (use none, filled or open)");
}
const ArrowMarker &arrow_marker(ArrowHead head) {
    for (const auto &marker : arrow_markers)
        if (head == marker.head) return marker;
    throw std::logic_error("invalid arrowhead");
}
template<typename Object>
std::optional<std::size_t> object_index(const std::vector<Object> &objects, const std::string &id) {
    for (std::size_t i = 0; i < objects.size(); ++i) if (objects[i].id == id) return i;
    return std::nullopt;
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
bool valid_box_dimensions(double width, double height) {
    return width > 0 && width <= 100000 && height > 0 && height <= 100000;
}
bool valid_paint(std::string_view color) {
    constexpr std::string_view hex_digits = "0123456789ABCDEFabcdef";
    return color.size() == 7 && color.front() == '#' &&
        color.find_first_not_of(hex_digits, 1) == std::string_view::npos;
}
std::string_view take_drawing_token(std::string_view &path) {
    const auto start = path.find_first_not_of(' ');
    if (start == std::string_view::npos) {
        path = {};
        return {};
    }
    path.remove_prefix(start);
    const auto token = path.substr(0, path.find(' '));
    path.remove_prefix(token.size());
    return token;
}
bool parse_drawing_coordinate(std::string_view token, double &coordinate) {
    if (token.empty()) return false;
    // Check the fixed decimal spelling before conversion, including values just above 1.
    const auto maximum_digit = token.front() == '1' ? '0' : '9';
    auto fraction = token;
    if (fraction.front() == '0' || fraction.front() == '1') fraction.remove_prefix(1);
    if (!fraction.empty() && (fraction.front() != '.' || fraction.size() == 1 ||
        std::any_of(fraction.begin() + 1, fraction.end(), [maximum_digit](char digit) {
            return digit < '0' || digit > maximum_digit;
        }))) return false;
    std::istringstream number{std::string(token)};
    number.imbue(std::locale::classic());
    return (number >> coordinate) && number.eof() && std::isfinite(coordinate) &&
        coordinate >= 0 && coordinate <= 1;
}
std::vector<PathCommand> parse_node_path(std::string_view path, const std::string &id,
                                        const char *part, bool optional, const char *operation = "set_node_drawing") {
    const auto invalid = [&](const char *message) {
        fail(-1, operation, id, std::string(part) + " path " + message);
    };
    if (path.empty() && optional) return {};
    if (path.size() > node_drawing_path_limit) invalid("exceeds 4096 bytes");
    const auto next_point = [&]() {
        Point point;
        if (!parse_drawing_coordinate(take_drawing_token(path), point.x) ||
            !parse_drawing_coordinate(take_drawing_token(path), point.y))
            invalid("coordinates must be decimals in [0,1]");
        return point;
    };
    enum class Subpath { NeedMove, NeedSegment, HaveSegment };
    auto state = Subpath::NeedMove;
    std::vector<PathCommand> commands;
    while (!path.empty()) {
        const auto token = take_drawing_token(path);
        if (token.empty()) break;
        const char op = token.front();
        if (token.size() != 1 || std::string_view("MLCZ").find(op) == std::string_view::npos)
            invalid("accepts only space-separated M, L, C and Z commands");
        if (op == 'M') {
            if (state == Subpath::NeedSegment) invalid("has a subpath with no segment");
            state = Subpath::NeedSegment;
        } else if (op == 'Z') {
            if (state != Subpath::HaveSegment) invalid("can close only a subpath with a segment");
            state = Subpath::NeedMove;
        } else {
            if (state == Subpath::NeedMove) invalid("must start each subpath with M");
            state = Subpath::HaveSegment;
        }
        PathCommand command{op, {}, {}, {}};
        if (op == 'C') {
            command.control1 = next_point();
            command.control2 = next_point();
        }
        if (op != 'Z') command.end = next_point();
        commands.push_back(command);
    }
    if (commands.empty() || state == Subpath::NeedSegment) invalid("requires a subpath with a segment");
    return commands;
}
bool same_node_path(const std::vector<PathCommand> &a, const std::vector<PathCommand> &b) {
    const auto same_point = [](Point p, Point q) { return p.x == q.x && p.y == q.y; };
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [&](const PathCommand &p, const PathCommand &q) {
        return p.op == q.op && same_point(p.end, q.end) &&
            same_point(p.control1, q.control1) && same_point(p.control2, q.control2);
    });
}
template<typename A, typename B>
bool overlaps(const A &a, Point ap, const B &b, Point bp) {
    return ap.x + a.width > bp.x + geometry_epsilon && bp.x + b.width > ap.x + geometry_epsilon &&
           ap.y + a.height > bp.y + geometry_epsilon && bp.y + b.height > ap.y + geometry_epsilon;
}
bool near(double a, double b) { return std::abs(a - b) <= geometry_epsilon; }
bool near(Point a, Point b) { return near(a.x, b.x) && near(a.y, b.y); }
Point resolve_anchor(const Snapshot &snapshot, std::size_t owner, Point offset) {
    const auto origin = snapshot.nodes[owner].position;
    return {origin.x + offset.x, origin.y + offset.y};
}
Point box_corner(const AnchoredBox &box, Point origin) {
    return {origin.x + box.width, origin.y + box.height};
}
std::vector<Point> resolve_anchored_boxes(const Snapshot &snapshot, const char *operation) {
    const auto &boxes = snapshot.input->anchored_boxes;
    std::vector<Point> origins;
    origins.reserve(boxes.size());
    for (const auto &box : boxes) {
        const auto origin = resolve_anchor(snapshot, box.owner, box.offset);
        if (!bounded(origin) || !bounded(box_corner(box, origin)))
            fail(-1, operation, box.id, "resolved anchored box is out of range");
        origins.push_back(origin);
    }
    return origins;
}
struct ResolvedSpan {
    std::vector<PathCommand> path;
    Point label_position;
};
ResolvedSpan resolve_span_path(const Span &span, Point source, Point target) {
    ResolvedSpan resolved{{{'M', source, {}, {}}, {'L', target, {}, {}}},
        {(source.x + target.x) / 2, (source.y + target.y) / 2 - span_label_lift}};
    if (!span.appearance || span.appearance->style == SpanStyle::Straight ||
        near(source.x, target.x) || near(source.y, target.y))
        return resolved;

    const bool horizontal = span.appearance->axis == Axis::X;
    const Point bend = horizontal ? Point{target.x, source.y} : Point{source.x, target.y};
    if (span.appearance->style == SpanStyle::Elbow) {
        resolved.path.insert(resolved.path.begin() + 1, PathCommand{'L', bend, {}, {}});
        resolved.label_position.y = bend.y - span_label_lift;
    } else {
        // Place the controls along their respective legs toward the bend.
        const auto toward_bend = [bend](Point endpoint) {
            return Point{endpoint.x + (bend.x - endpoint.x) * (2.0 / 3.0),
                         endpoint.y + (bend.y - endpoint.y) * (2.0 / 3.0)};
        };
        const auto control1 = toward_bend(source), control2 = toward_bend(target);
        resolved.path.back() = {'C', target, control1, control2};
        resolved.label_position = {(source.x + 3 * control1.x + 3 * control2.x + target.x) / 8,
                                   (source.y + 3 * control1.y + 3 * control2.y + target.y) / 8 - span_label_lift};
    }
    return resolved;
}
std::vector<ResolvedSpan> resolve_spans(const Snapshot &snapshot, const char *operation) {
    const auto &spans = snapshot.input->spans;
    std::vector<ResolvedSpan> result;
    result.reserve(spans.size());
    for (const auto &span : spans) {
        const auto source = resolve_anchor(snapshot, span.source, span.source_offset);
        const auto target = resolve_anchor(snapshot, span.target, span.target_offset);
        if (!bounded(source) || !bounded(target))
            fail(-1, operation, span.id, "resolved span endpoint is out of range");
        if (span.loop_reach) {
            const auto rightmost = std::max(source.x, target.x);
            const auto outer = rightmost + *span.loop_reach;
            if (outer > position_limit)
                fail(-1, operation, span.id, "resolved loop span turn is out of range");
            if (near(source.y, target.y) || outer <= rightmost)
                fail(-1, operation, span.id, "resolved loop span has coincident bends");
            result.push_back({{{'M', source, {}, {}}, {'L', {outer, source.y}, {}, {}},
                {'L', {outer, target.y}, {}, {}}, {'L', target, {}, {}}},
                {(source.x + outer) / 2, source.y - span_label_lift}});
        } else {
            if (near(source, target))
                fail(-1, operation, span.id, "resolved span endpoints coincide");
            result.push_back(resolve_span_path(span, source, target));
        }
        if (span.caption_offset) {
            auto &label = result.back().label_position;
            label.x += span.caption_offset->x;
            label.y += span.caption_offset->y;
        }
    }
    return result;
}
Axis parse_axis(std::string_view axis, const char *operation, const std::string &id) {
    if (axis == "x") return Axis::X;
    if (axis == "y") return Axis::Y;
    fail(-1, operation, id, "unknown axis (use x or y)");
}
const char *axis_name(Axis axis) { return axis == Axis::X ? "x" : "y"; }
void set_pin_mask(Node &node, unsigned mask) {
    node.pinned = mask == 3;
    node.axis_pins = node.pinned ? 0 : mask;
}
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
        if (enforce_pins) {
            for (const auto axis : {Axis::X, Axis::Y})
                if ((nodes[i].pin_mask() & axis_bit(axis)) &&
                    !near(coordinate(nodes[i].position, axis), coordinate(nodes[i].anchor, axis)))
                    fail(-1, operation, nodes[i].id, std::string("candidate violates an exact ") + axis_name(axis) + " pin");
        }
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
                for (const auto &relation : input->axis_relations)
                    if (relation.first == i || relation.second == i || relation.first == j || relation.second == j)
                        fail(-1, operation, relation.id,
                            "node '" + nodes[i].id + "' overlaps node '" + nodes[j].id + "'");
            }
            fail(-1, operation, nodes[i].id, "node overlaps " + nodes[j].id);
        }
    }
}
void validate_axis_relations(const std::vector<Node> &nodes, const LayoutInput &input, const char *operation) {
    for (const auto &relation : input.axis_relations) {
        const auto &first = nodes[relation.first], &second = nodes[relation.second];
        const auto axis = relation.axis;
        const double a = coordinate(first.position, axis), b = coordinate(second.position, axis);
        const double extent = axis_extent(first, axis);
        const bool matches = relation.gap ? b - a - extent >= *relation.gap - geometry_epsilon :
            near(b - a, (extent - axis_extent(second, axis)) / 2);
        if (!matches) fail(-1, operation, relation.id, std::string(relation.gap ? "separation" : "alignment") +
            " on axis " + axis_name(axis) + " is unsatisfied between nodes '" + first.id + "' and '" + second.id + "'");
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
        std::optional<Bounds> fitted;
        if (frame.minimum_extent) {
            const auto &extent = *frame.minimum_extent;
            include_bounds(fitted, extent.origin, extent.width, extent.height);
        }
        if (const auto &contents = bounds[index]) {
            const auto &box = *contents;
            const Bounds padded{
                {box.top_left.x - frame.padding, box.top_left.y - frame.padding - container_title_height},
                {box.bottom_right.x + frame.padding, box.bottom_right.y + frame.padding}
            };
            if (fitted) {
                include_bounds(fitted, padded.top_left, 0, 0);
                include_bounds(fitted, padded.bottom_right, 0, 0);
            } else fitted = padded;
        }
        if (!fitted) {
            if (require_complete) fail(-1, operation, frame.id, "empty container has no geometry");
            frame.position = {};
            frame.width = frame.height = 0;
            continue;
        }
        bounds[index] = fitted;
        frame.position = fitted->top_left;
        if (!bounded(frame.position) || !bounded(fitted->bottom_right))
            fail(-1, operation, frame.id, "container is outside the world bounds");
        frame.width = fitted->bottom_right.x - frame.position.x;
        frame.height = fitted->bottom_right.y - frame.position.y;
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
bool cyclic(const LayoutInput &input) {
    const auto node_count = input.nodes.size();
    const auto object_count = node_count + input.containers.size();
    std::vector<std::vector<std::size_t>> outgoing(object_count);
    std::vector<std::size_t> degree(object_count, 0), ready;
    for (const auto &edge : input.edges) {
        const auto source = edge.source + (edge.source_frame ? node_count : 0);
        const auto target = edge.target + (edge.target_frame ? node_count : 0);
        outgoing[source].push_back(target);
        ++degree[target];
    }
    for (std::size_t i = 0; i < object_count; ++i) if (degree[i] == 0) ready.push_back(i);
    for (std::size_t at = 0; at < ready.size(); ++at)
        for (const auto target : outgoing[ready[at]])
            if (--degree[target] == 0) ready.push_back(target);
    return ready.size() != object_count;
}
void check_capabilities(const LayoutInput &input, int flags) {
    if (input.has_cycles && !(flags & 1)) fail(-6, "position", "", "positioner does not support cycles");
    if (input.settings.use_previous && !input.has_previous)
        fail(-5, "position", "", "previous positions are unavailable");
    if (input.settings.use_previous && !(flags & 2))
        fail(-6, "position", "", "positioner does not support requested previous-position seeding");
    if (!(flags & 4)) for (const auto &node : input.nodes)
        if (node.pin_mask()) fail(-6, "position", node.id, "positioner does not support hard pins");
}
Point port_offset(const Port &port) {
    switch (port.side) {
    case PortSide::West: return {0, port.fraction};
    case PortSide::East: return {1, port.fraction};
    case PortSide::North: return {port.fraction, 0};
    case PortSide::South: return {port.fraction, 1};
    }
    throw std::logic_error("invalid port side");
}
template<typename Rectangle>
Point port_position(const Rectangle &owner, const Port &port) {
    const auto offset = port_offset(port);
    return {owner.position.x + owner.width * offset.x, owner.position.y + owner.height * offset.y};
}
PortSide opposite(PortSide side) {
    switch (side) {
    case PortSide::West: return PortSide::East;
    case PortSide::East: return PortSide::West;
    case PortSide::North: return PortSide::South;
    case PortSide::South: return PortSide::North;
    }
    throw std::logic_error("invalid port side");
}
Point port_normal(PortSide side) {
    switch (side) {
    case PortSide::West: return {-1, 0};
    case PortSide::East: return {1, 0};
    case PortSide::North: return {0, -1};
    case PortSide::South: return {0, 1};
    }
    throw std::logic_error("invalid port side");
}
Avoid::ConnDirFlags avoid_direction(PortSide side) {
    switch (side) {
    case PortSide::West: return Avoid::ConnDirLeft;
    case PortSide::East: return Avoid::ConnDirRight;
    case PortSide::North: return Avoid::ConnDirUp;
    case PortSide::South: return Avoid::ConnDirDown;
    }
    throw std::logic_error("invalid port side");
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

    double scale = preference.weight;
    for (const auto member : component) scale = std::max(scale, baseline[member].movement_weight);
    double mass = 0;
    for (const auto member : component) mass += baseline[member].movement_weight / scale;
    const double weight = preference.weight / scale;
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
std::vector<Agraph_t *> dot_clusters(Agraph_t *graph, const std::vector<Container> &frames) {
    std::vector<Agraph_t *> clusters(frames.size());
    std::vector<std::size_t> pending;
    for (std::size_t i = 0; i < frames.size(); ++i) {
        for (std::optional<std::size_t> next = i; next && !clusters[*next]; next = frames[*next].parent)
            pending.push_back(*next);
        while (!pending.empty()) {
            const auto index = pending.back();
            pending.pop_back();
            const auto &frame = frames[index];
            if (frame.padding > position_limit)
                fail(-1, "position", frame.id, "container padding exceeds the world bounds");
            auto *parent = frame.parent ? clusters[*frame.parent] : graph;
            std::string name = "cluster_" + std::to_string(index);
            clusters[index] = agsubg(parent, name.data(), 1);
            if (!clusters[index]) fail(-4, "position", frame.id, "cannot create dot cluster");
            // dot cluster margins are symmetric and in points. Reserve the title band
            // during placement, then derive the exact asymmetric frame from its children.
            attribute(clusters[index], "margin", number(std::ceil(frame.padding + container_title_height)));
        }
    }
    return clusters;
}
double edge_label_width(std::string_view label) {
    // Standard sans-serif ASCII advances in thousandths of an em. Include
    // headroom for the browser's fallback metrics and wide Unicode glyphs.
    static constexpr std::array<int, 95> advances{{
        278, 278, 355, 556, 556, 889, 667, 191, 333, 333, 389, 584, 278, 333, 278, 278,
        556, 556, 556, 556, 556, 556, 556, 556, 556, 556, 278, 278, 584, 584, 584, 556,
        1015, 667, 667, 722, 722, 667, 611, 778, 722, 278, 500, 667, 556, 833, 722, 778,
        667, 778, 722, 667, 611, 722, 667, 944, 667, 667, 611, 278, 278, 278, 469, 556,
        333, 556, 556, 500, 556, 556, 278, 556, 556, 222, 222, 500, 222, 833, 556, 556,
        556, 556, 333, 500, 278, 556, 500, 722, 500, 500, 500, 334, 260, 334, 584,
    }};
    double width = 0;
    for (const unsigned char byte : label) {
        if (byte >= 32 && byte <= 126) width += advances[byte - 32];
        else if (byte >= 192) width += 1250;
        else if (byte < 32) width += advances.front();
    }
    return 1.08 * width * span_label_size / 1000;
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
    attribute(call.graph, "ranksep", number(dot_rank_separation / 72));
    attribute(call.graph, "splines", "none");
    const bool neato = algorithm == "neato";
    if (neato) for (const auto &edge : input.edges)
        if (!edge.node_only()) fail(-6, "position", edge.id, "neato does not place frame endpoints");
    const bool pinned = std::any_of(input.nodes.begin(), input.nodes.end(), [](const Node &n) { return n.pinned; });
    snapshot.profile = neato ? (pinned ? "neato-KK" : "neato-major")
                             : (input.containers.empty() ? "dot" : "dot-clusters");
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
    const auto clusters = neato ? std::vector<Agraph_t *>{} : dot_clusters(call.graph, input.containers);
    std::vector<std::size_t> first_leaf(clusters.size(), no_index);
    std::vector<Agnode_t *> nodes;
    for (std::size_t i = 0; i < snapshot.nodes.size(); ++i) {
        std::string id = "n" + std::to_string(i);
        auto parent = snapshot.nodes[i].parent;
        auto *scope = !neato && parent ? clusters[*parent] : call.graph;
        auto *node = agnode(scope, id.data(), 1);
        if (!node) fail(-4, "layout", snapshot.nodes[i].id, "cannot create layout node");
        nodes.push_back(node);
        if (!neato) {
            while (parent && first_leaf[*parent] == no_index) {
                first_leaf[*parent] = i;
                parent = input.containers[*parent].parent;
            }
        }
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
    for (std::size_t i = 0; i < first_leaf.size(); ++i)
        if (first_leaf[i] == no_index)
            fail(-1, "position", input.containers[i].id, "empty container has no geometry");
    for (std::size_t i = 0; i < snapshot.edges.size(); ++i) {
        const auto &edge = snapshot.edges[i];
        // Frame connections can influence ranks through a stable descendant. Only
        // this private placement graph uses a proxy. Routing uses the named port.
        const auto source = edge.source_frame ? first_leaf[edge.source] : edge.source;
        const auto target = edge.target_frame ? first_leaf[edge.target] : edge.target;
        if (source == target) continue;
        std::string id = "e" + std::to_string(i);
        auto *native_edge = agedge(call.graph, nodes[source], nodes[target], id.data(), 1);
        if (!native_edge)
            fail(-4, "layout", edge.id, "cannot create layout edge");
        const double caption_room = edge.label.empty() ? 0 :
            measure_text({input.caption_family, 12, 400}, edge.label).centred_width() + 2 * clearance;
        if (neato) {
            const auto &a = input.nodes[edge.source], &b = input.nodes[edge.target];
            const auto minimum = std::max(a.width, b.width) + std::max(a.height, b.height) + 96;
            attribute(native_edge, "len", number(std::max(minimum, (a.width + b.width) / 2 + caption_room) / 72));
        } else if (caption_room > dot_rank_separation) {
            attribute(native_edge, "minlen", number(std::ceil(caption_room / dot_rank_separation)));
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

struct Endpoint {
    std::size_t index;
    bool frame;
    const std::string &port;
};
std::array<Endpoint, 2> endpoints(const Edge &edge) {
    return {{{edge.source, edge.source_frame, edge.source_port},
             {edge.target, edge.target_frame, edge.target_port}}};
}
std::optional<std::size_t> endpoint_parent(const Snapshot &snapshot, const Endpoint &end) {
    return end.frame ? snapshot.containers[end.index].parent : snapshot.nodes[end.index].parent;
}
const std::string &endpoint_id(const Snapshot &snapshot, const Endpoint &end) {
    return end.frame ? snapshot.containers[end.index].id : snapshot.nodes[end.index].id;
}
std::optional<std::size_t> enclosing_frame(const Snapshot &snapshot, const Edge &edge) {
    const auto [source, target] = endpoints(edge);
    const auto &frames = snapshot.containers;
    if (source.frame && is_ancestor(frames, source.index, endpoint_parent(snapshot, target))) return source.index;
    if (target.frame && is_ancestor(frames, target.index, endpoint_parent(snapshot, source))) return target.index;
    return std::nullopt;
}
std::vector<std::size_t> blocked_frames(const Snapshot &snapshot, const Edge &edge) {
    std::vector<bool> traversable(snapshot.containers.size(), false);
    for (const auto &end : endpoints(edge)) {
        auto parent = endpoint_parent(snapshot, end);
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
struct Attachment {
    Point point;
    PortSide direction;
    unsigned pin;
};
std::size_t canonical_port_index(const std::vector<Port> &ports, std::size_t index) {
    // Coincident aliases on one side share a native visibility pin. Keep
    // every public name, but route aliases through the first pin class.
    for (std::size_t i = 0; i < index; ++i)
        if (ports[i].side == ports[index].side && ports[i].fraction == ports[index].fraction) return i;
    return index;
}
Attachment attachment(const Snapshot &snapshot, const Endpoint &end,
                      std::optional<std::size_t> interior) {
    const auto &ports = end.frame ? snapshot.containers[end.index].ports : snapshot.nodes[end.index].ports;
    const auto index = object_index(ports, end.port).value();
    const auto &port = ports[index];
    const auto point = end.frame ? port_position(snapshot.containers[end.index], port)
                                 : port_position(snapshot.nodes[end.index], port);
    return {point, end.frame && interior == end.index ? opposite(port.side) : port.side,
            static_cast<unsigned>(canonical_port_index(ports, index) + 1)};
}
template<typename Rectangle>
bool segment_hits(Point a, Point b, const Rectangle &box, double buffer = clearance) {
    const double left = box.position.x - buffer;
    const double right = box.position.x + box.width + buffer;
    const double top = box.position.y - buffer;
    const double bottom = box.position.y + box.height + buffer;
    if (near(a.y, b.y))
        return a.y > top + geometry_epsilon && a.y < bottom - geometry_epsilon &&
               std::max(a.x, b.x) > left + geometry_epsilon && std::min(a.x, b.x) < right - geometry_epsilon;
    return a.x > left + geometry_epsilon && a.x < right - geometry_epsilon &&
           std::max(a.y, b.y) > top + geometry_epsilon && std::min(a.y, b.y) < bottom - geometry_epsilon;
}
void validate_route(const Snapshot &snapshot, const Edge &edge,
                    const std::vector<std::size_t> &blocked, std::optional<std::size_t> interior) {
    const auto &points = edge.points;
    if (points.size() < 2) fail(-3, "route", edge.id, "router returned no usable route");
    const auto ends = endpoints(edge);
    const auto &source = ends[0];
    const auto &target = ends[1];
    const auto check_terminal = [&](const Endpoint &end, Point point, Point next, const char *role) {
        const auto port = attachment(snapshot, end, interior);
        if (!near(point, port.point)) fail(-3, "route", edge.id, std::string("route ") + role +
            " does not meet named port '" + endpoint_id(snapshot, end) + "." + end.port +
            "': measured (" + number(point.x) + "," + number(point.y) + "), expected (" +
            number(port.point.x) + "," + number(port.point.y) + ")");
        const auto normal = port_normal(port.direction);
        const double dx = next.x - point.x, dy = next.y - point.y;
        const double run = dx * normal.x + dy * normal.y;
        if (!near(dx * normal.y - dy * normal.x, 0) || run <= geometry_epsilon)
            fail(-3, "route", edge.id, "route violates the port direction");
        if (end.frame && run < clearance - geometry_epsilon)
            fail(-3, "route", edge.id, "route violates frame port clearance");
    };
    check_terminal(source, points.front(), points[1], "source");
    check_terminal(target, points.back(), points[points.size() - 2], "target");
    const auto terminal_at = [&](bool frame, std::size_t index, std::size_t segment) {
        return (segment == 1 && source.frame == frame && source.index == index) ||
               (segment + 1 == points.size() && target.frame == frame && target.index == index);
    };
    for (std::size_t i = 0; i < points.size(); ++i) {
        const auto point = points[i];
        if (!finite(point)) fail(-3, "route", edge.id, "non-finite route point");
        if (interior) {
            const auto &frame = snapshot.containers[*interior];
            if (point.x < frame.position.x - geometry_epsilon ||
                point.x > frame.position.x + frame.width + geometry_epsilon ||
                point.y < frame.position.y - geometry_epsilon ||
                point.y > frame.position.y + frame.height + geometry_epsilon)
                fail(-3, "route", edge.id, "route leaves enclosing container " + frame.id);
        }
        if (i == 0) continue;
        if (!near(points[i - 1].x, point.x) && !near(points[i - 1].y, point.y))
            fail(-3, "route", edge.id, "non-orthogonal route segment");
        for (const std::size_t frame : blocked) {
            if (terminal_at(true, frame, i)) continue;
            const auto &container = snapshot.containers[frame];
            if (segment_hits(points[i - 1], point, container))
                fail(-3, "route", edge.id, "route violates clearance at container " + container.id);
        }
        for (std::size_t n = 0; n < snapshot.nodes.size(); ++n) {
            if (terminal_at(false, n, i)) continue;
            if (segment_hits(points[i - 1], point, snapshot.nodes[n]))
                fail(-3, "route", edge.id, "route violates clearance at node " + snapshot.nodes[n].id);
        }
    }
}
void route_group(Snapshot &snapshot, const std::vector<std::size_t> &blocked,
                 const std::vector<std::size_t> &edges, std::optional<std::size_t> interior,
                 double ideal_distance, const Edge *wider_edge = nullptr) {
    constexpr unsigned first_frame_id = 129;
    Avoid::Router router(Avoid::OrthogonalRouting);
    router.setRoutingParameter(Avoid::shapeBufferDistance, clearance);
    // libavoid reduces this target locally when the channel cannot fit it.
    router.setRoutingParameter(Avoid::idealNudgingDistance, ideal_distance);
    const auto add_shape = [&](Point position, double width, double height, unsigned id) {
        Avoid::Rectangle rectangle(Avoid::Point(position.x, position.y),
                                   Avoid::Point(position.x + width, position.y + height));
        return new Avoid::ShapeRef(&router, rectangle, id); // Router owns shapes, pins and connectors.
    };
    const auto add_pins = [](Avoid::ShapeRef *shape, const std::vector<Port> &ports) {
        for (std::size_t i = 0; i < ports.size(); ++i) {
            if (canonical_port_index(ports, i) != i) continue;
            const auto &port = ports[i];
            const auto offset = port_offset(port);
            auto *pin = new Avoid::ShapeConnectionPin(shape, static_cast<unsigned>(i + 1),
                offset.x, offset.y, true, 0, avoid_direction(port.side));
            pin->setExclusive(false);
        }
    };
    std::vector<Avoid::ShapeRef *> nodes(snapshot.nodes.size());
    for (std::size_t i = 0; i < snapshot.nodes.size(); ++i) {
        const auto &node = snapshot.nodes[i];
        const double extra = wider_edge && !wider_edge->has_node_endpoint(i)
            ? *wider_edge->requested_clearance - clearance : 0;
        // A frame hides its children at default clearance. A larger node buffer
        // can extend past the frame, so register these wider obstacles as well.
        if (extra == 0 && std::any_of(blocked.begin(), blocked.end(), [&](std::size_t frame) {
            return is_ancestor(snapshot.containers, frame, node.parent);
        })) continue;
        nodes[i] = add_shape({node.position.x - extra, node.position.y - extra},
                             node.width + 2 * extra, node.height + 2 * extra, static_cast<unsigned>(i + 1));
        if (extra == 0) add_pins(nodes[i], node.ports);
    }
    std::vector<Avoid::ShapeRef *> frames(snapshot.containers.size());
    for (const std::size_t frame : blocked) {
        const auto &container = snapshot.containers[frame];
        frames[frame] = add_shape(container.position, container.width, container.height,
                                  first_frame_id + static_cast<unsigned>(frame));
        add_pins(frames[frame], container.ports);
    }
    const auto first_connector_id = first_frame_id + static_cast<unsigned>(snapshot.containers.size()) +
                                    (interior ? 4 : 0);
    if (interior) {
        // Buffer each temporary wall so its inner obstacle edge is the actual
        // frame edge. The walls meet outside the available routing rectangle.
        const auto &frame = snapshot.containers[*interior];
        const auto [x, y] = frame.position;
        const double right = x + frame.width, bottom = y + frame.height;
        const double border = 2 * clearance;
        add_shape({x - border, y - border}, frame.width + 2 * border, clearance, first_connector_id - 4);
        add_shape({x - border, bottom + clearance}, frame.width + 2 * border, clearance, first_connector_id - 3);
        add_shape({x - border, y}, clearance, frame.height, first_connector_id - 2);
        add_shape({right + clearance, y}, clearance, frame.height, first_connector_id - 1);
    }
    const auto inside = [interior](const Endpoint &end) { return end.frame && interior == end.index; };
    const auto conn_end = [&](const Endpoint &end) {
        const auto port = attachment(snapshot, end, interior);
        if (inside(end)) {
            // Route from the end of a fixed inward run. Forbid doubling back
            // along the run, then splice the exact port point onto the result.
            const auto normal = port_normal(port.direction);
            const auto directions = Avoid::ConnDirAll & ~avoid_direction(opposite(port.direction));
            return Avoid::ConnEnd(Avoid::Point(port.point.x + normal.x * clearance,
                                             port.point.y + normal.y * clearance), directions);
        }
        return Avoid::ConnEnd(end.frame ? frames[end.index] : nodes[end.index], port.pin);
    };
    std::vector<Avoid::ConnRef *> connectors;
    for (const std::size_t index : edges) {
        const auto &edge = snapshot.edges[index];
        const auto [source, target] = endpoints(edge);
        auto *connector = new Avoid::ConnRef(&router, first_connector_id + static_cast<unsigned>(index));
        connector->setRoutingType(Avoid::ConnType_Orthogonal);
        connector->setEndpoints(conn_end(source), conn_end(target));
        connectors.push_back(connector);
    }
    router.processTransaction();
    for (std::size_t i = 0; i < connectors.size(); ++i) {
        const auto &polyline = connectors[i]->displayRoute();
        auto &edge = snapshot.edges[edges[i]];
        const auto [source, target] = endpoints(edge);
        auto &points = edge.points;
        const auto append = [&](Point point) {
            if (points.empty() || !near(points.back(), point)) points.push_back(point);
        };
        if (inside(source)) append(attachment(snapshot, source, interior).point);
        for (const auto &point : polyline.ps) append({point.x, point.y});
        if (inside(target)) append(attachment(snapshot, target, interior).point);
        validate_route(snapshot, edge, blocked, interior);
    }
}
void enforce_edge_clearance(Snapshot &snapshot, std::size_t index, const std::vector<std::size_t> &blocked,
                            double ideal_distance) {
    auto &edge = snapshot.edges[index];
    const double buffer = edge.requested_clearance.value_or(clearance);
    if (buffer == clearance) return;
    const auto obstruction = [&]() -> const Node * {
        for (std::size_t n = 0; n < snapshot.nodes.size(); ++n) {
            if (edge.has_node_endpoint(n)) continue;
            const auto &node = snapshot.nodes[n];
            for (std::size_t p = 1; p < edge.points.size(); ++p)
                if (segment_hits(edge.points[p - 1], edge.points[p], node, buffer)) return &node;
        }
        return nullptr;
    };
    const auto *blocker = obstruction();
    if (!blocker) return;
    const auto reject = [&](const std::string &reason) {
        fail(-3, "route", edge.id, "cannot meet requested clearance " + number(buffer) + " pt: " + reason);
    };
    for (std::size_t n = 0; n < snapshot.nodes.size(); ++n) {
        if (edge.has_node_endpoint(n)) continue;
        const auto &node = snapshot.nodes[n];
        for (Point terminal : {edge.points.front(), edge.points.back()})
            if (segment_hits(terminal, terminal, node, buffer))
                reject("named port is within clearance of node " + node.id);
    }

    // Keep the jointly routed siblings and the named terminal shapes.
    // Clearance requests have node endpoints, so there is no interior frame.
    edge.points.clear();
    try {
        route_group(snapshot, blocked, {index}, std::nullopt, ideal_distance, &edge);
    } catch (const Error &error) {
        reject("near node " + blocker->id + ": " + error.diagnostic.message);
    }
    if (const auto *remaining = obstruction()) reject("route is too close to node " + remaining->id);
}
void route_reporting_group(Snapshot &snapshot, std::size_t manager, const std::vector<std::size_t> &edges) {
    const auto stem = attachment(snapshot, endpoints(snapshot.edges[edges.front()])[1], std::nullopt).point;
    const auto &manager_id = snapshot.nodes[manager].id;
    const auto report_port = [&](std::size_t index) {
        return attachment(snapshot, endpoints(snapshot.edges[index])[0], std::nullopt).point;
    };
    double highest_report = std::numeric_limits<double>::infinity();
    for (const auto index : edges) highest_report = std::min(highest_report, report_port(index).y);
    const double gap = highest_report - stem.y;
    const double bar = stem.y + gap / 2;
    // Use the corridor above the highest report even if the reports have
    // different y positions after an edit. One lane joins every branch.
    for (const auto index : edges) {
        auto &edge = snapshot.edges[index];
        const auto drop = report_port(index);
        const bool straight = near(drop.x, stem.x);
        if (gap <= geometry_epsilon || (!straight && gap < 2 * clearance - geometry_epsilon))
            fail(-3, "route", edge.id, "reporting group '" + manager_id + "' has insufficient vertical clearance");
        edge.points = {drop};
        if (!straight) {
            edge.points.push_back({drop.x, bar});
            edge.points.push_back({stem.x, bar});
        }
        edge.points.push_back(stem);
        try {
            validate_route(snapshot, edge, blocked_frames(snapshot, edge), std::nullopt);
        } catch (const Error &error) {
            fail(error.diagnostic.code, "route", edge.id,
                 "reporting group '" + manager_id + "': " + error.diagnostic.message);
        }
    }
}
void route_trunk_group(Snapshot &snapshot, const std::string &id, const std::vector<std::size_t> &edges) {
    const auto &first = snapshot.edges[edges.front()];
    const auto source = attachment(snapshot, endpoints(first)[0], enclosing_frame(snapshot, first));
    const auto reject = [&](const std::string &message) { fail(-3, "route", id, "trunk group: " + message); };
    if (source.direction != PortSide::East && source.direction != PortSide::West)
        reject("requires an east or west source port");
    const auto first_target = attachment(snapshot, endpoints(first)[1], enclosing_frame(snapshot, first));
    const double forward = source.direction == PortSide::East ? 1 : -1;
    if (forward * (first_target.point.x - source.point.x) < 2 * clearance - geometry_epsilon)
        reject("requires at least 16 points between facing attachments");
    const double bus = (source.point.x + first_target.point.x) / 2;
    std::vector<double> target_heights;
    for (const auto index : edges) {
        auto &edge = snapshot.edges[index];
        const auto interior = enclosing_frame(snapshot, edge);
        const auto from = attachment(snapshot, endpoints(edge)[0], interior);
        const auto target = attachment(snapshot, endpoints(edge)[1], interior);
        if (!near(from.point, source.point) || from.direction != source.direction ||
            target.direction != opposite(source.direction) || !near(target.point.x, first_target.point.x))
            reject("requires one shared source and aligned opposite-facing target ports");
        for (const auto height : target_heights)
            if (std::abs(height - target.point.y) < 2 * clearance - geometry_epsilon)
                reject("target attachments must be at least 16 points apart");
        target_heights.push_back(target.point.y);
        edge.points = {source.point, {bus, source.point.y}};
        if (!near(source.point.y, target.point.y)) edge.points.push_back({bus, target.point.y});
        edge.points.push_back(target.point);
        try {
            validate_route(snapshot, edge, blocked_frames(snapshot, edge), interior);
        } catch (const Error &error) {
            reject("edge '" + edge.id + "': " + error.diagnostic.message);
        }
    }
}
void route(Snapshot &snapshot, double ideal_distance) {
    // Endpoints sharing the same obstacle set can be routed in one transaction.
    using Scope = std::pair<std::vector<std::size_t>, std::optional<std::size_t>>;
    std::map<Scope, std::vector<std::size_t>> groups;
    std::map<std::size_t, std::vector<std::size_t>> reporting_groups;
    std::map<std::string, std::vector<std::size_t>> trunk_groups;
    for (std::size_t i = 0; i < snapshot.edges.size(); ++i) {
        const auto &edge = snapshot.edges[i];
        if (!edge.routing_group.empty()) trunk_groups[edge.routing_group].push_back(i);
        else if (edge.reporting) reporting_groups[edge.target].push_back(i);
        else groups[{blocked_frames(snapshot, edge), enclosing_frame(snapshot, edge)}].push_back(i);
    }
    for (const auto &[manager, edges] : reporting_groups) route_reporting_group(snapshot, manager, edges);
    for (const auto &[id, edges] : trunk_groups) route_trunk_group(snapshot, id, edges);
    for (const auto &[scope, edges] : groups) {
        route_group(snapshot, scope.first, edges, scope.second, ideal_distance);
        for (const auto index : edges) enforce_edge_clearance(snapshot, index, scope.first, ideal_distance);
    }
}
std::string xml(std::string_view text) {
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
} // namespace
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
namespace {
std::string_view connector_style_name(ConnectorStyle style) {
    for (const auto &[name, value] : connector_styles)
        if (value == style) return name;
    throw std::logic_error("invalid connector style");
}
std::string_view span_style_name(SpanStyle style) {
    for (const auto &[name, value] : span_styles)
        if (value == style) return name;
    throw std::logic_error("invalid span style");
}
const SpacingPreset &connector_spacing_preset(ConnectorSpacing mode) {
    for (const auto &preset : connector_spacing_presets)
        if (preset.mode == mode) return preset;
    throw std::logic_error("invalid connector spacing");
}
std::string_view port_side_name(PortSide side) {
    for (const auto &[name, value] : port_sides)
        if (value == side) return name;
    throw std::logic_error("invalid port side");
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
void serialize_path(std::ostream &geometry, const std::vector<PathCommand> &path) {
    geometry << '[';
    for (std::size_t i = 0; i < path.size(); ++i) {
        if (i) geometry << ',';
        const auto &command = path[i];
        geometry << "[\"" << command.op << '"';
        if (command.op == 'C')
            geometry << ',' << command.control1.x << ',' << command.control1.y
                     << ',' << command.control2.x << ',' << command.control2.y;
        if (command.op != 'Z') geometry << ',' << command.end.x << ',' << command.end.y;
        geometry << ']';
    }
    geometry << ']';
}
void draw_world_path(std::ostream &svg, const std::vector<PathCommand> &path) {
    svg << " d=\"";
    for (std::size_t i = 0; i < path.size(); ++i) {
        if (i) svg << ' ';
        const auto &command = path[i];
        svg << command.op;
        if (command.op == 'C')
            svg << command.control1.x << ' ' << command.control1.y << ' '
                << command.control2.x << ' ' << command.control2.y << ' ';
        if (command.op != 'Z') svg << command.end.x << ' ' << command.end.y;
    }
    svg << '"';
}
void serialize_node_drawing(std::ostream &geometry, const NodeDrawing &drawing) {
    geometry << ",\"shape\":" << json(drawing.shape) << ",\"drawing\":{\"outline\":";
    serialize_path(geometry, drawing.outline);
    geometry << ",\"detail\":";
    serialize_path(geometry, drawing.detail);
    geometry << ",\"fill\":" << json(drawing.fill) << ",\"stroke\":" << json(drawing.stroke) << '}';
}
void draw_node_path(std::ostream &svg, const Node &node, const std::vector<PathCommand> &path,
    std::string_view part, std::string_view fill, std::string_view stroke) {
    svg << "<path data-part=\"" << part << "\" d=\"";
    const auto write_point = [&](Point point) {
        svg << ' ' << node.position.x + point.x * node.width
            << ' ' << node.position.y + point.y * node.height;
    };
    for (std::size_t i = 0; i < path.size(); ++i) {
        if (i) svg << ' ';
        const auto &command = path[i];
        svg << command.op;
        if (command.op == 'C') {
            write_point(command.control1);
            write_point(command.control2);
        }
        if (command.op != 'Z') write_point(command.end);
    }
    svg << "\" fill=\"" << fill << "\" stroke=\"" << stroke << "\"/>";
}
void write_node_texts(std::ostream &geometry, const Node &node) {
    geometry << ",\"texts\":[";
    for (std::size_t i = 0; i < node.texts.size(); ++i) {
        const auto &run = node.texts[i];
        const Point point{node.position.x + run.anchor.x * node.width, node.position.y + run.anchor.y * node.height};
        if (i) geometry << ',';
        geometry << "{\"id\":" << json(run.id) << ",\"text\":" << json(run.text)
                 << ",\"align\":" << json(run.align) << ",\"style\":" << json(run.style)
                 << ",\"anchor\":[" << run.anchor.x << ',' << run.anchor.y
                 << "],\"point\":[" << point.x << ',' << point.y << "]}";
    }
    geometry << ']';
}
void draw_node_texts(std::ostream &svg, const Node &node, std::size_t index, const Theme &theme) {
    svg << "<clipPath id=\"text-clip-" << index << "\"><rect x=\"" << node.position.x
        << "\" y=\"" << node.position.y << "\" width=\"" << node.width << "\" height=\"" << node.height
        << "\"/></clipPath><g clip-path=\"url(#text-clip-" << index
        << ")\" font-family=\"" << (theme.typeface.empty() ? "system-ui,sans-serif" : theme.typeface)
        << "\" fill=\"" << theme.text << "\">";
    for (std::size_t i = 0; i < node.texts.size(); ++i) {
        const auto &run = node.texts[i];
        const Point point{node.position.x + run.anchor.x * node.width, node.position.y + run.anchor.y * node.height};
        svg << "<text data-text-id=\"" << xml(run.id) << "\" x=\"" << point.x << "\" y=\"" << point.y
            << "\" dominant-baseline=\"middle\" text-anchor=\"" << run.align << '"';
        if (run.style == "normal") svg << " font-size=\"12\"";
        else svg << " font-size=\"14\" font-weight=\"600\"";
        if (run.style == "underline") svg << " text-decoration=\"underline\"";
        svg << '>' << xml(run.text) << "</text>";
    }
    svg << "</g>";
}
using MarkPaths = std::vector<std::vector<PathCommand>>;
void write_node_marks(std::ostream &geometry, const Node &node, MarkPaths &marks) {
    const auto locate = [&node](Point unit) {
        return Point{node.position.x + unit.x * node.width, node.position.y + unit.y * node.height};
    };
    geometry << ",\"marks\":[";
    for (std::size_t i = 0; i < node.marks.size(); ++i) {
        const auto &mark = node.marks[i];
        const auto id = node.id + ':' + mark.id;
        const auto anchor = locate(mark.anchor);
        auto path = mark.outline;
        for (auto &command : path) {
            if (command.op == 'Z') continue;
            command.end = locate(command.end);
            if (command.op == 'C') {
                command.control1 = locate(command.control1);
                command.control2 = locate(command.control2);
            }
        }
        if (i) geometry << ',';
        geometry << "{\"id\":" << json(id) << ",\"datum\":" << json(mark.id) << ",\"kind\":" << json(mark.kind)
                 << ",\"label\":" << json(mark.label) << ",\"unit\":" << json(mark.unit) << ",\"value\":" << mark.value;
        if (mark.share) geometry << ",\"share\":" << *mark.share;
        geometry << ",\"anchor\":[" << anchor.x << ',' << anchor.y << "],\"local\":["
                 << mark.anchor.x << ',' << mark.anchor.y << "],\"fill\":" << json(mark.fill)
                 << ",\"stroke\":" << json(mark.stroke) << ",\"outline\":";
        serialize_path(geometry, mark.outline);
        geometry << ",\"path\":";
        serialize_path(geometry, path);
        geometry << '}';
        marks.push_back(std::move(path));
    }
    geometry << ']';
}
void draw_node_marks(std::ostream &svg, const Node &node, const MarkPaths &marks) {
    for (std::size_t i = 0; i < node.marks.size(); ++i) {
        const auto &mark = node.marks[i];
        const auto id = node.id + ':' + mark.id;
        svg << "<path data-mark=\"" << xml(id) << "\" data-mark-kind=\"" << xml(mark.kind) << '"';
        draw_world_path(svg, marks[i]);
        svg << " fill=\"" << mark.fill << "\" stroke=\"" << mark.stroke << "\"><title>"
            << xml(mark.label) << "</title></path>";
    }
}
void draw_frame(std::ostream &svg, const Container &frame, std::size_t index, const Theme &theme) {
    const auto label = xml(frame.label);
    svg << "<g id=\"c" << index << "\" data-id=\"" << xml(frame.id)
        << "\"><title>" << label << "</title><rect x=\"" << frame.position.x
        << "\" y=\"" << frame.position.y << "\" width=\"" << frame.width << "\" height=\"" << frame.height
        << "\" fill=\"" << theme.frame_fill << "\" stroke=\"" << theme.frame_stroke << "\"/>";
    if (frame.minimum_extent) {
        const double divider = frame.position.y + container_title_height;
        svg << "<line x1=\"" << frame.position.x << "\" y1=\"" << divider << "\" x2=\""
            << frame.position.x + frame.width << "\" y2=\"" << divider << "\" stroke=\"" << theme.frame_stroke << "\"/>";
    }
    svg << "<svg x=\"" << frame.position.x << "\" y=\"" << frame.position.y << "\" width=\"" << frame.width
        << "\" height=\"" << container_title_height << "\" overflow=\"hidden\">"
        << "<text x=\"" << (theme.canvas.empty() ? frame.width / 2 : frame.padding)
        << "\" y=\"" << container_title_height / 2 << "\" "
        << (theme.canvas.empty() ? "text-anchor=\"middle\"" : "text-anchor=\"start\" font-weight=\"600\"")
        << " dominant-baseline=\"middle\" font-family=\"" << (!theme.typeface.empty() ? theme.typeface :
            (theme.canvas.empty() ? "sans-serif" : "system-ui,sans-serif")) << "\""
        << " font-size=\"12\" fill=\"" << theme.text << "\">" << label << "</text></svg></g>\n";
}
void serialize_frame_ports(std::ostream &geometry, const Container &frame) {
    if (frame.ports.empty()) return;
    geometry << ",\"ports\":{";
    for (std::size_t i = 0; i < frame.ports.size(); ++i) {
        const auto &port = frame.ports[i];
        const auto point = port_position(frame, port);
        if (i) geometry << ',';
        geometry << json(port.id) << ":{\"side\":\"" << port_side_name(port.side)
                 << "\",\"fraction\":" << port.fraction << ",\"point\":["
                 << point.x << ',' << point.y << "]}";
    }
    geometry << '}';
}
void draw_frame_ports(std::ostream &svg, const Container &frame, const Theme &theme) {
    for (const auto &port : frame.ports) {
        const auto point = port_position(frame, port);
        const auto id = xml(port.id);
        svg << "<circle data-frame=\"" << xml(frame.id) << "\" data-port=\"" << id
            << "\" cx=\"" << point.x << "\" cy=\"" << point.y
            << "\" r=\"3\" fill=\"" << theme.connector << "\"><title>" << id << "</title></circle>\n";
    }
}
void draw_arrow_id(std::ostream &svg, ArrowHead head, EdgeStyle style) {
    svg << arrow_marker(head).id;
    if (style != EdgeStyle::Default) svg << '-' << edge_style_name(style);
}
void draw_arrow_markers(std::ostream &svg, const Theme &theme, const std::vector<Edge> &edges,
                        const std::vector<Span> &spans) {
    std::array<bool, edge_style_names.size()> filled{}, open{};
    filled[0] = true;
    open[0] = std::any_of(spans.begin(), spans.end(), [](const Span &span) { return span.head == ArrowHead::Open; });
    for (const auto &edge : edges) {
        if (edge.head == ArrowHead::Filled) filled[edge_style_index(edge.style)] = true;
        if (edge.head == ArrowHead::Open) open[edge_style_index(edge.style)] = true;
    }
    // Explicit marker paint keeps SVG and raster backends in agreement.
    svg << "<defs>";
    for (std::size_t index = 0; index < edge_style_names.size(); ++index) {
        const auto style = static_cast<EdgeStyle>(index);
        const auto &stroke = edge_stroke(theme, style);
        if (filled[index]) {
            svg << "<marker id=\"";
            draw_arrow_id(svg, ArrowHead::Filled, style);
            svg << "\" viewBox=\"0 0 8 8\" refX=\"8\" refY=\"4\" "
                << "markerWidth=\"8\" markerHeight=\"8\" markerUnits=\"userSpaceOnUse\" orient=\"auto\">"
                << "<path d=\"M0 0 L8 4 L0 8 Z\" fill=\"" << stroke << "\"/></marker>";
        }
        if (open[index]) {
            svg << "<marker id=\"";
            draw_arrow_id(svg, ArrowHead::Open, style);
            svg << "\" viewBox=\"-1 -1 10 10\" refX=\"8\" refY=\"4\" "
                << "markerWidth=\"10\" markerHeight=\"10\" markerUnits=\"userSpaceOnUse\" orient=\"auto\">"
                << "<path d=\"M0 0 L8 4 L0 8\" fill=\"none\" stroke=\"" << stroke
                << "\" stroke-width=\"" << connector_stroke_width
                << "\" stroke-linejoin=\"round\" stroke-linecap=\"round\"/></marker>";
        }
    }
    svg << "</defs>\n";
}
void draw_arrow_end(std::ostream &svg, ArrowHead head, EdgeStyle style = EdgeStyle::Default) {
    if (head == ArrowHead::None) return;
    svg << " marker-end=\"url(#";
    draw_arrow_id(svg, head, style);
    svg << ")\"";
}
double span_label_width(std::string_view label) {
    // Reserve one em per ASCII character and two for each other UTF-8 scalar.
    double result = 0;
    for (unsigned char byte : label) {
        if (byte < 128) result += span_label_size;
        else if (byte >= 192) result += 2 * span_label_size;
    }
    return result;
}
double default_span_stroke_width(SpanLine line) {
    return line == SpanLine::Guide ? 1.0 : connector_stroke_width;
}
void draw_connector_label(std::ostream &svg, std::string_view text, Point label, const Theme &theme) {
    svg << "<text x=\"" << label.x << "\" y=\"" << label.y << "\" text-anchor=\"middle\" font-family=\""
        << (!theme.typeface.empty() ? theme.typeface : (theme.canvas.empty() ? "sans-serif" : "system-ui,sans-serif"))
        << "\" font-size=\"" << span_label_size
        << "\" fill=\"" << theme.text << "\" stroke=\"" << (theme.canvas.empty() ? "#ffffff" : theme.canvas)
        << "\" stroke-width=\"" << span_label_halo << "\" stroke-linejoin=\"round\" paint-order=\"stroke\">"
        << xml(text) << "</text>";
}
struct ConnectorCaption {
    Point anchor;
    Bounds ink;
};
Bounds caption_ink(Point anchor, double width) {
    const double halo = span_label_halo / 2;
    return {{anchor.x - width / 2 - halo, anchor.y - span_label_size - halo},
            {anchor.x + width / 2 + halo, anchor.y + span_label_size / 3 + halo}};
}
bool intersects(Bounds a, Bounds b) {
    return a.top_left.x < b.bottom_right.x && b.top_left.x < a.bottom_right.x &&
           a.top_left.y < b.bottom_right.y && b.top_left.y < a.bottom_right.y;
}
ConnectorCaption place_caption(const Edge &edge, const std::vector<Bounds> &occupied, double width) {
    const auto clear = [&](Point point) {
        const auto ink = caption_ink(point, width);
        return std::none_of(occupied.begin(), occupied.end(), [&](Bounds box) { return intersects(ink, box); });
    };
    double longest = -1, best_length = -1;
    Point best, fallback = edge.points.front();
    for (std::size_t i = 1; i < edge.points.size(); ++i) {
        const auto a = edge.points[i - 1], b = edge.points[i];
        const Point center{(a.x + b.x) / 2, (a.y + b.y) / 2};
        const double length = std::abs(a.x - b.x) + std::abs(a.y - b.y);
        if (length > longest) {
            longest = length;
            fallback = {center.x, center.y - span_label_lift};
        }
        if (length <= best_length) continue;
        const double side = width / 2 + span_label_lift;
        const auto choices = near(a.y, b.y)
            ? std::array<Point, 2>{{{center.x, center.y - span_label_lift},
                                    {center.x, center.y + span_label_size + span_label_lift}}}
            : std::array<Point, 2>{{{center.x - side, center.y + span_label_size / 3},
                                    {center.x + side, center.y + span_label_size / 3}}};
        for (const auto point : choices) {
            if (!clear(point)) continue;
            best = point;
            best_length = length;
            break;
        }
    }
    if (best_length >= 0) return {best, caption_ink(best, width)};

    // Exact placements can leave too little room along any segment. Keep the
    // caption centred on the longest segment and find the nearest free y.
    const auto outside = [&](bool upward) {
        Point point = fallback;
        for (;;) {
            const auto ink = caption_ink(point, width);
            Point next = point;
            for (const auto box : occupied) {
                if (!intersects(ink, box)) continue;
                if (upward) next.y = std::min(next.y, box.top_left.y - (ink.bottom_right.y - point.y) - span_label_lift);
                else next.y = std::max(next.y, box.bottom_right.y + (point.y - ink.top_left.y) + span_label_lift);
            }
            if (next.y == point.y) return point;
            point = next;
        }
    };
    const auto above = outside(true), below = outside(false);
    best = fallback.y - above.y <= below.y - fallback.y ? above : below;
    return {best, caption_ink(best, width)};
}
void draw_span(std::ostream &svg, const Span &span, const ResolvedSpan &resolved,
    std::size_t index, const Theme &theme) {
    const bool guide = span.line == SpanLine::Guide;
    svg << "<g id=\"s" << index << "\" data-span-id=\"" << xml(span.id)
        << "\"><path fill=\"none\" stroke=\"" << theme.connector
        << "\" stroke-width=\"" << span.stroke_width << '"';
    if (guide) svg << " opacity=\"0.5\"";
    if (span.line != SpanLine::Solid) svg << " stroke-dasharray=\"5 4\"";
    draw_arrow_end(svg, span.head);
    draw_world_path(svg, resolved.path);
    svg << "/>";
    if (!span.label.empty()) draw_connector_label(svg, span.label, resolved.label_position, theme);
    svg << "</g>\n";
}
void serialize_span(std::ostream &geometry, const std::vector<Node> &nodes,
    const Span &span, const ResolvedSpan &resolved) {
    geometry << "{\"id\":" << json(span.id) << ",\"source\":" << json(nodes[span.source].id)
             << ",\"target\":" << json(nodes[span.target].id)
             << ",\"source_offset\":[" << span.source_offset.x << ',' << span.source_offset.y
             << "],\"target_offset\":[" << span.target_offset.x << ',' << span.target_offset.y
             << "],\"points\":[";
    for (std::size_t i = 0; i < resolved.path.size(); ++i) {
        if (i) geometry << ',';
        const auto point = resolved.path[i].end;
        geometry << '[' << point.x << ',' << point.y << ']';
    }
    geometry << "],\"label\":" << json(span.label) << ",\"line\":\""
             << (span.line == SpanLine::Guide ? "guide" : span.line == SpanLine::Dashed ? "dashed" : "solid")
             << "\",\"head\":\"" << arrow_marker(span.head).name << '"';
    if (span.stroke_width != default_span_stroke_width(span.line))
        geometry << ",\"stroke_width\":" << span.stroke_width;
    if (span.appearance) {
        geometry << ",\"style\":\"" << span_style_name(span.appearance->style)
                 << "\",\"axis\":\"" << (span.appearance->axis == Axis::X ? "horizontal" : "vertical")
                 << "\",\"path\":";
        serialize_path(geometry, resolved.path);
    }
    if (span.caption_offset)
        geometry << ",\"caption_offset\":[" << span.caption_offset->x << ',' << span.caption_offset->y << ']';
    if (!span.label.empty())
        geometry << ",\"label_position\":[" << resolved.label_position.x << ',' << resolved.label_position.y << ']';
    geometry << '}';
}
void draw_anchored_box(std::ostream &svg, const AnchoredBox &box, Point origin) {
    svg << "<rect data-box-id=\"" << xml(box.id) << "\" x=\"" << origin.x << "\" y=\"" << origin.y
        << "\" width=\"" << box.width << "\" height=\"" << box.height << "\" fill=\"" << box.fill
        << "\" stroke=\"" << box.stroke << "\" stroke-width=\"" << box_stroke_width << "\"/>\n";
}
void write_anchored_box(std::ostream &geometry, const AnchoredBox &box, const Node &owner, Point origin) {
    geometry << "{\"id\":" << json(box.id) << ",\"owner\":" << json(owner.id)
             << ",\"offset\":[" << box.offset.x << ',' << box.offset.y << "],\"x\":" << origin.x
             << ",\"y\":" << origin.y << ",\"width\":" << box.width << ",\"height\":" << box.height
             << ",\"fill\":" << json(box.fill) << ",\"stroke\":" << json(box.stroke) << '}';
}
constexpr double graph_margin = 16;

// Both panels share a scale and a fitted frame. Header copy lives outside
// the graph, so it cannot be mistaken for evidence in a model or a proof.
struct Comparison {
    std::string title, first, second, note;
    double panel_width, panel_height;
    std::vector<std::string> changes;
    std::vector<std::vector<PathCommand>> clearance_paths;
    std::vector<double> sizes{};
    double width() const { return 2 * panel_width + 24; }
    double unit() const { return panel_width / 480; }
    double header() const { return (title.empty() ? 61 : 103) * unit(); }
    double height() const { return header() + panel_height + (note.empty() ? 8 : 51) * unit(); }
};

void draw_comparison(std::ostream &svg, const Comparison &pair, const Theme &theme) {
    const auto unit = pair.unit();
    const auto body = pair.header();
    const auto font = theme.typeface.empty() ? "system-ui,sans-serif" : theme.typeface;
    const auto &accent = edge_stroke(theme, EdgeStyle::Accent);
    const auto &change = edge_stroke(theme, EdgeStyle::Warning);
    std::size_t heading = 0;
    auto text = [&](std::string_view role, const std::string &value, double x, double y, const std::string &colour) {
        if (value.empty()) return;
        const double fitted = pair.sizes.at(heading++);
        svg << "<text data-part=\"" << role << "\" x=\"" << x << "\" y=\"" << y
            << "\" fill=\"" << colour << "\" font-family=\"" << font
            << "\" font-weight=\"600\" font-size=\"" << fitted << "\">" << xml(value) << "</text>\n";
    };
    const double inset = graph_margin;
    const double full = pair.width() - 2 * inset;
    text("title", pair.title, inset, 31 * unit, theme.text);
    for (int side = 0; side != 2; ++side) {
        const double x = inset + side * (pair.panel_width + 24);
        const double width = pair.panel_width - 2 * inset;
        const auto &ink = side ? change : accent;
        svg << "<rect x=\"" << x << "\" y=\"" << body - 53 * unit << "\" width=\"" << width
            << "\" height=\"" << 2.5 * unit << "\" fill=\"" << ink << "\"/>\n";
        text("panel", side ? "AFTER" : "BEFORE", x, body - 31 * unit, ink);
        text(side ? "after" : "before", side ? pair.second : pair.first,
            x, body - 7 * unit, theme.text);
    }
    svg << "<path d=\"M" << pair.width() / 2 << ' ' << body - 53 * unit << " v"
        << pair.panel_height + 53 * unit << "\" stroke=\"" << theme.frame_stroke << "\" opacity=\"0.35\"/>\n";
    if (!pair.note.empty()) {
        svg << "<rect x=\"" << inset << "\" y=\"" << body + pair.panel_height << "\" width=\"" << full
            << "\" height=\"" << 36 * unit << "\" rx=\"" << 5 * unit << "\" fill=\"" << change
            << "\" fill-opacity=\"0.09\"/>\n";
        text("note", pair.note, inset * 2, body + pair.panel_height + 23 * unit, theme.text);
    }
}
void write_comparison(std::ostream &geometry, Comparison &pair) {
    const auto body = pair.header();
    const auto unit = pair.unit();
    const auto fit = [&](const char *role, const std::string &text, double width, double size) {
        if (text.empty()) return;
        const double fitted = std::min(size * unit, width / std::max(edge_label_width(text) * 1.12 / span_label_size, 1.0));
        if (fitted < 12 * unit) fail(-1, "compare", role, "shorten the text to fit the comparison");
        pair.sizes.push_back(fitted);
    };
    fit("title", pair.title, pair.width() - 2 * graph_margin, 26);
    for (int side = 0; side != 2; ++side) {
        fit("panel", side ? "AFTER" : "BEFORE", pair.panel_width - 2 * graph_margin, 12);
        fit(side ? "after" : "before", side ? pair.second : pair.first, pair.panel_width - 2 * graph_margin, 19);
    }
    fit("note", pair.note, pair.width() - 4 * graph_margin, 15);
    geometry << ",\"comparison\":{\"title\":" << json(pair.title)
             << ",\"before\":" << json(pair.first) << ",\"after\":" << json(pair.second)
             << ",\"note\":" << json(pair.note) << ",\"panel_width\":" << pair.panel_width
             << ",\"panel_height\":" << pair.panel_height << ",\"offset_x\":" << pair.panel_width + 24
             << ",\"offset_y\":" << body << '}';
}
} // namespace

// All data needed to paint after document close belongs to the snapshot.
// The JSON and SVG encoders share paths, label anchors and shape transforms.
struct Drawing {
    std::vector<std::vector<PathCommand>> paths;
    std::vector<double> widths;
    std::vector<std::optional<ConnectorCaption>> captions;
    std::vector<ResolvedSpan> spans;
    std::vector<Point> boxes;
    std::vector<std::size_t> frame_order;
    std::vector<MarkPaths> marks;
    std::optional<Comparison> comparison;
    TextStyle style;
    struct Label { Point centre; LabelBlock block; };
    std::vector<std::optional<Label>> labels;
};

namespace {
void write_run(std::ostream &geometry, Point centre, const TextMetrics &m, const std::string &text,
               const std::vector<LabelLine> *lines = nullptr) {
    // Keep bearings relative to the layout origin. Both centres refer to the
    // logical rectangle, including for scripts with a non-zero origin.
    const double x = centre.x - m.logical.x - m.logical.width / 2;
    const double y = centre.y - m.logical.y - m.logical.height / 2;
    auto rect = [&](TextRect r) {
        geometry << '[' << x + r.x << ',' << y + r.y << ',' << r.width << ',' << r.height << ']';
    };
    geometry << "{\"text\":" << json(text)
             << ",\"centre\":[" << centre.x << ',' << centre.y << "],\"logical\":";
    rect(m.logical);
    geometry << ",\"ink\":";
    rect(m.ink);
    geometry << ",\"baseline\":" << y + m.baseline << ",\"missing\":" << m.missing << ",\"faces\":[";
    for (std::size_t i = 0; i < m.faces.size(); ++i) {
        if (i) geometry << ',';
        geometry << json(m.faces[i]);
    }
    if (lines && !lines->empty()) {
        geometry << "],\"lines\":[";
        for (const auto &line : *lines) {
            if (&line != &lines->front()) geometry << ',';
            write_run(geometry, {centre.x, centre.y + line.offset_y}, line.metrics, line.text);
        }
    }
    geometry << "]}";
}

void serialize(Snapshot &snapshot, ConnectorStyle style, std::string_view spacing, const Theme &theme,
               const std::optional<Preference> &preference, const std::vector<ResolvedSpan> &resolved_spans,
               const std::vector<Point> &box_origins, const Comparison *pair = nullptr) {
    auto drawing = std::make_shared<Drawing>();
    drawing->style = label_style(theme);
    drawing->spans = resolved_spans;
    drawing->boxes = box_origins;
    drawing->marks.resize(snapshot.nodes.size());
    drawing->labels.resize(snapshot.nodes.size());
    for (std::size_t i = 0; i < snapshot.nodes.size(); ++i) {
        const auto &node = snapshot.nodes[i];
        if (node.texts.empty())
            drawing->labels[i] = Drawing::Label{{node.position.x + node.width / 2, node.position.y + node.height / 2},
                measure_block(drawing->style, node.wrapped_label.empty() ? node.label : node.wrapped_label)};
    }
    double left = std::numeric_limits<double>::infinity(), top = left;
    double right = -left, bottom = -left;
    auto bounds = [&](Point p, double extent = 0) {
        left = std::min(left, p.x - extent); top = std::min(top, p.y - extent);
        right = std::max(right, p.x + extent); bottom = std::max(bottom, p.y + extent);
    };
    const auto path_bounds = [&](const std::vector<PathCommand> &path, double extent) {
        for (const auto &command : path) {
            bounds(command.end, extent);
            // The control polygon contains the full Bézier segment.
            if (command.op == 'C') {
                bounds(command.control1, extent);
                bounds(command.control2, extent);
            }
        }
    };
    const auto label_bounds = [&](std::string_view text, Point label) {
        const auto half_width = span_label_width(text) / 2;
        bounds({label.x - half_width, label.y - 2 * span_label_size}, span_label_halo / 2);
        bounds({label.x + half_width, label.y + span_label_size}, span_label_halo / 2);
    };
    for (const auto &frame : snapshot.containers) {
        bounds(frame.position);
        bounds({frame.position.x + frame.width, frame.position.y + frame.height});
    }
    for (const auto &node : snapshot.nodes) {
        bounds(node.position);
        bounds({node.position.x + node.width, node.position.y + node.height});
    }
    auto &paths = drawing->paths;
    paths.reserve(snapshot.edges.size());
    for (std::size_t i = 0; i < snapshot.edges.size(); ++i) {
        const auto &edge = snapshot.edges[i];
        for (Point p : edge.points) bounds(p);
        const auto edge_style = edge.reporting || !edge.routing_group.empty() ? ConnectorStyle::Square : style;
        const auto &path = pair && !pair->clearance_paths[i].empty()
            ? paths.emplace_back(pair->clearance_paths[i])
            : paths.emplace_back(connector_path(snapshot, edge, edge_style, blocked_frames(snapshot, edge)));
        path_bounds(path, 0);
    }
    const auto edge_stroke_width = [&](std::size_t index) {
        return pair && !pair->changes[index].empty() ? 2.5 : connector_stroke_width;
    };
    const auto &spans = snapshot.input->spans;
    const auto &boxes = snapshot.input->anchored_boxes;
    for (std::size_t i = 0; i < boxes.size(); ++i) {
        bounds(box_origins[i], box_stroke_width / 2);
        bounds(box_corner(boxes[i], box_origins[i]), box_stroke_width / 2);
    }
    for (std::size_t i = 0; i < spans.size(); ++i) {
        const auto &span = spans[i];
        const auto &resolved = resolved_spans[i];
        // The right-angle elbow and loop miters extend half a stroke on each axis.
        // Keep the historical bounds for guides with their default width.
        const auto extent = span.stroke_width == default_span_stroke_width(span.line)
            ? connector_stroke_width / 2 : span.stroke_width / 2;
        path_bounds(resolved.path, extent);
        if (span.head != ArrowHead::None) bounds(resolved.path.back().end, arrow_extent);
        if (!span.label.empty()) label_bounds(span.label, resolved.label_position);
    }
    auto &captions = drawing->captions;
    captions.resize(snapshot.edges.size());
    if (std::any_of(snapshot.edges.begin(), snapshot.edges.end(), [](const Edge &edge) { return !edge.label.empty(); })) {
        std::vector<Bounds> occupied;
        const auto occupy = [&](Point at, double width, double height) {
            occupied.push_back({at, {at.x + width, at.y + height}});
        };
        for (const auto &node : snapshot.nodes) occupy(node.position, node.width, node.height);
        for (const auto &frame : snapshot.containers) occupy(frame.position, frame.width, container_title_height);
        for (std::size_t i = 0; i < boxes.size(); ++i) occupy(box_origins[i], boxes[i].width, boxes[i].height);
        for (std::size_t i = 0; i < spans.size(); ++i) {
            if (!spans[i].label.empty())
                occupied.push_back(caption_ink(resolved_spans[i].label_position, span_label_width(spans[i].label)));
        }
        for (std::size_t i = 0; i < snapshot.edges.size(); ++i) {
            const auto &edge = snapshot.edges[i];
            if (edge.label.empty()) continue;
            captions[i] = place_caption(edge, occupied, measure_text(caption_style(theme), edge.label).centred_width());
            const auto ink = captions[i]->ink;
            occupied.push_back(ink);
            bounds(ink.top_left);
            bounds(ink.bottom_right);
        }
    }
    left -= graph_margin; top -= graph_margin;
    right += graph_margin; bottom += graph_margin;
    if (pair) {
        left = top = 0;
        right = pair->width();
        bottom = pair->height();
    }
    snapshot.minimum = {left, top};
    snapshot.maximum = {right, bottom};
    snapshot.theme = theme;
    snapshot.style = style;
    snapshot.spacing = spacing;
    std::ostringstream geometry;
    geometry.imbue(std::locale::classic());
    geometry << std::setprecision(17);
    geometry << "{\"version\":1,\"units\":\"pt\",\"orientation\":\"x-right-y-down\",\"connector_style\":\""
             << connector_style_name(style) << "\",\"connector_spacing\":\"" << spacing << "\",\"bounds\":["
             << left << ',' << top << ',' << right - left << ',' << bottom - top << ']'
             << ",\"edge_label_size\":" << span_label_size;
    const bool has_containers = !snapshot.containers.empty();
    if (!theme.typeface.empty()) geometry << ",\"typeface\":" << json(theme.typeface);
    if (!theme.canvas.empty()) {
        geometry << ",\"theme\":{\"canvas\":" << json(theme.canvas) << ",\"frame_fill\":" << json(theme.frame_fill)
                 << ",\"frame_stroke\":" << json(theme.frame_stroke) << ",\"connector\":" << json(theme.connector)
                 << ",\"text\":" << json(theme.text) << '}';
    }
    if (pair) {
        drawing->comparison = *pair;
        write_comparison(geometry, *drawing->comparison);
    }
    if (!snapshot.edges.empty()) {
        geometry << ",\"edge_palette\":{";
        for (std::size_t index = 0; index < edge_style_names.size(); ++index) {
            const auto role = static_cast<EdgeStyle>(index);
            if (index) geometry << ',';
            geometry << '"' << edge_style_name(role) << "\":" << json(edge_stroke(theme, role));
        }
        geometry << '}';
    }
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
            if (frame.minimum_extent) {
                const auto &extent = *frame.minimum_extent;
                geometry << ",\"minimum_extent\":[" << extent.origin.x << ',' << extent.origin.y
                         << ',' << extent.width << ',' << extent.height << ']';
            }
            serialize_membership(geometry, snapshot.containers, frame.parent, frame.position);
            serialize_frame_ports(geometry, frame);
            geometry << '}';
            // Paint ancestors first even when a nested child was declared before its parent.
            for (std::optional<std::size_t> next = i; next && !drawn[*next]; next = snapshot.containers[*next].parent) {
                ancestors.push_back(*next);
                drawn[*next] = true;
            }
            while (!ancestors.empty()) {
                const auto index = ancestors.back();
                ancestors.pop_back();
                drawing->frame_order.push_back(index);
            }
        }
        geometry << ']';
    }
    if (!spans.empty()) {
        geometry << ",\"spans\":[";
        for (std::size_t i = 0; i < spans.size(); ++i) {
            if (i) geometry << ',';
            serialize_span(geometry, snapshot.nodes, spans[i], resolved_spans[i]);
        }
        geometry << ']';
    }
    if (!boxes.empty()) {
        geometry << ",\"anchored_boxes\":[";
        for (std::size_t i = 0; i < boxes.size(); ++i) {
            if (i) geometry << ',';
            const auto &box = boxes[i];
            write_anchored_box(geometry, box, snapshot.nodes[box.owner], box_origins[i]);
        }
        geometry << ']';
    }
    geometry << ",\"nodes\":[";
    for (std::size_t i = 0; i < snapshot.nodes.size(); ++i) {
        const auto &node = snapshot.nodes[i];
        if (i) geometry << ',';
        geometry << "{\"id\":" << json(node.id) << ",\"label\":" << json(node.label)
                 << ",\"x\":" << node.position.x << ",\"y\":" << node.position.y
                 << ",\"width\":" << node.width << ",\"height\":" << node.height
                 << ",\"pinned\":" << (node.pinned ? "true" : "false") << ",\"pin\":["
                 << (node.pin_mask() & 1 ? node.anchor.x : 0) << ','
                 << (node.pin_mask() & 2 ? node.anchor.y : 0) << ']';
        if (node.axis_pins) geometry << ",\"pin_axes\":" << node.axis_pins;
        if (node.movement_weight != 1) geometry << ",\"movement_weight\":" << node.movement_weight;
        geometry << ",\"ports\":{";
        for (std::size_t p = 0; p < node.ports.size(); ++p) {
            const auto &port = node.ports[p];
            const auto point = port_position(node, port);
            if (p) geometry << ',';
            geometry << json(port.id) << ":[" << point.x << ',' << point.y << ']';
        }
        geometry << '}';
        if (node.ports.size() > 2) {
            geometry << ",\"port_definitions\":{";
            for (std::size_t p = 0; p < node.ports.size(); ++p) {
                const auto &port = node.ports[p];
                if (p) geometry << ',';
                geometry << json(port.id) << ":{\"side\":\"" << port_side_name(port.side)
                    << "\",\"fraction\":" << port.fraction << '}';
            }
            geometry << '}';
        }
        if (has_containers) serialize_membership(geometry, snapshot.containers, node.parent, node.position);
        if (node.drawing) serialize_node_drawing(geometry, *node.drawing);
        if (!node.marks.empty()) write_node_marks(geometry, node, drawing->marks[i]);
        if (!node.texts.empty()) write_node_texts(geometry, node);
        if (drawing->labels[i] && !node.label.empty()) {
            const auto &label = *drawing->labels[i];
            if (!node.wrapped_label.empty()) geometry << ",\"wrapped_label\":" << json(node.wrapped_label);
            geometry << ",\"label_run\":";
            write_run(geometry, label.centre, label.block.metrics, node.label, &label.block.lines);
        }
        geometry << '}';
    }
    geometry << "],\"drawing\":{\"version\":1,\"engine\":\"Pango\",\"engine_version\":" << json(text_engine_version())
             << ",\"family\":" << json(drawing->style.family) << ",\"size\":" << drawing->style.size
             << ",\"weight\":" << drawing->style.weight << ",\"frame_order\":[";
    for (std::size_t i = 0; i < drawing->frame_order.size(); ++i) {
        if (i) geometry << ',';
        geometry << json(snapshot.containers[drawing->frame_order[i]].id);
    }
    geometry << "]},\"edges\":[";
    drawing->widths.reserve(snapshot.edges.size());
    for (std::size_t i = 0; i < snapshot.edges.size(); ++i) {
        const auto &edge = snapshot.edges[i];
        drawing->widths.push_back(edge_stroke_width(i));
        const auto [source, target] = endpoints(edge);
        if (i) geometry << ',';
        geometry << "{\"id\":" << json(edge.id) << ",\"source\":" << json(endpoint_id(snapshot, source))
                 << ",\"source_port\":" << json(edge.source_port) << ",\"target\":"
                 << json(endpoint_id(snapshot, target)) << ",\"target_port\":" << json(edge.target_port) << ",\"points\":[";
        for (std::size_t p = 0; p < edge.points.size(); ++p) {
            if (p) geometry << ',';
            geometry << '[' << edge.points[p].x << ',' << edge.points[p].y << ']';
        }
        geometry << "],\"path\":";
        serialize_path(geometry, paths[i]);
        geometry << ",\"style\":\"" << edge_style_name(edge.style)
                 << "\",\"stroke\":" << json(edge_stroke(theme, edge.style))
                 << ",\"stroke_width\":" << drawing->widths.back();
        if (edge.requested_clearance) geometry << ",\"clearance\":" << *edge.requested_clearance;
        if (captions[i]) {
            const auto [label, ink] = *captions[i];
            geometry << ",\"label\":" << json(edge.label) << ",\"label_position\":[" << label.x << ',' << label.y << ']'
                     << ",\"label_bounds\":[" << ink.top_left.x << ',' << ink.top_left.y << ','
                     << ink.bottom_right.x - ink.top_left.x << ',' << ink.bottom_right.y - ink.top_left.y << ']';
        }
        if (edge.head != ArrowHead::Filled) geometry << ",\"head\":\"" << arrow_marker(edge.head).name << '"';
        if (pair && !pair->changes[i].empty()) geometry << ",\"change\":" << json(pair->changes[i]);
        if (edge.reporting) geometry << ",\"reporting_group\":" << json(snapshot.nodes[edge.target].id);
        if (!edge.routing_group.empty()) geometry << ",\"routing_group\":" << json(edge.routing_group)
            << ",\"routing_kind\":\"trunk\"";
        geometry << '}';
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
    geometry << ']';
    std::map<std::string, std::vector<std::size_t>> trunk_groups;
    for (std::size_t i = 0; i < snapshot.edges.size(); ++i)
        if (!snapshot.edges[i].routing_group.empty()) trunk_groups[snapshot.edges[i].routing_group].push_back(i);
    if (!trunk_groups.empty()) {
        geometry << ",\"routing_groups\":[";
        bool comma = false;
        for (const auto &[id, members] : trunk_groups) {
            if (comma) geometry << ',';
            comma = true;
            const auto &first = snapshot.edges[members.front()];
            const auto source = first.points.front(), junction = first.points[1];
            double top_bus = source.y, bottom_bus = source.y;
            geometry << "{\"id\":" << json(id) << ",\"kind\":\"trunk\",\"edges\":[";
            for (std::size_t i = 0; i < members.size(); ++i) {
                const auto &edge = snapshot.edges[members[i]];
                if (i) geometry << ',';
                geometry << json(edge.id);
                top_bus = std::min(top_bus, edge.points.back().y);
                bottom_bus = std::max(bottom_bus, edge.points.back().y);
            }
            geometry << "],\"stem\":[[" << source.x << ',' << source.y << "],[" << junction.x << ',' << junction.y
                << "]],\"bus\":[[" << junction.x << ',' << top_bus << "],[" << junction.x << ',' << bottom_bus << "]]}";
        }
        geometry << ']';
    }
    geometry << ",\"constraints\":[";
    bool wrote_constraint = false;
    const auto next_constraint = [&] {
        if (wrote_constraint) geometry << ',';
        wrote_constraint = true;
    };
    for (const auto &relation : input.constraints) {
        next_constraint();
        geometry << "{\"id\":" << json(relation.id) << ",\"kind\":\"above\",\"upper\":"
                 << json(snapshot.nodes[relation.upper].id) << ",\"lower\":" << json(snapshot.nodes[relation.lower].id)
                 << ",\"gap\":" << relation.gap << '}';
    }
    for (const auto &relation : input.axis_relations) {
        next_constraint();
        geometry << "{\"id\":" << json(relation.id) << ",\"kind\":"
                 << json(relation.gap ? "separation" : "alignment") << ",\"axis\":" << json(axis_name(relation.axis))
                 << ",\"first\":" << json(snapshot.nodes[relation.first].id)
                 << ",\"second\":" << json(snapshot.nodes[relation.second].id);
        if (relation.gap) geometry << ",\"gap\":" << *relation.gap;
        geometry << '}';
    }
    for (const auto &spring : input.edge_lengths) {
        next_constraint();
        const auto &edge = snapshot.edges[spring.edge];
        const auto &a = snapshot.nodes[edge.source], &b = snapshot.nodes[edge.target];
        const auto actual = std::hypot((b.position.x - a.position.x) + (b.width - a.width) / 2,
                                      (b.position.y - a.position.y) + (b.height - a.height) / 2);
        geometry << "{\"id\":" << json(spring.id) << ",\"kind\":\"edge-length\",\"edge\":" << json(edge.id)
                 << ",\"length\":" << spring.length << ",\"weight\":" << spring.weight << ",\"actual\":" << actual
                 << ",\"residual\":" << std::abs(actual - spring.length) << '}';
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
    snapshot.geometry = geometry.str();
    snapshot.drawing = std::move(drawing);
}
} // namespace

std::string Snapshot::svg() const {
    if (!drawing) return {};
    const auto &snapshot = *this;
    const auto &paths = drawing->paths;
    const auto &captions = drawing->captions;
    const auto &resolved_spans = drawing->spans;
    const auto &spans = input->spans;
    const auto &boxes = input->anchored_boxes;
    const auto &pair = drawing->comparison;
    const auto left = minimum.x, top = minimum.y, right = maximum.x, bottom = maximum.y;
    std::ostringstream svg;
    svg.imbue(std::locale::classic());
    svg << std::setprecision(17);
    svg << "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"" << left << ' ' << top
        << ' ' << right - left << ' ' << bottom - top << "\" width=\"" << right - left
        << "pt\" height=\"" << bottom - top << "pt\">\n";
    draw_arrow_markers(svg, theme, snapshot.edges, spans);
    if (!theme.canvas.empty()) {
        svg << "<rect data-part=\"canvas\" x=\"" << left << "\" y=\"" << top << "\" width=\""
            << right - left << "\" height=\"" << bottom - top << "\" fill=\"" << theme.canvas << "\"/>\n";
    }
    if (pair) draw_comparison(svg, *pair, theme);
    for (auto index : drawing->frame_order) draw_frame(svg, containers[index], index, theme);
    for (const auto &frame : containers) draw_frame_ports(svg, frame, theme);
    for (std::size_t i = 0; i < snapshot.edges.size(); ++i) {
        const auto &edge = snapshot.edges[i];
        svg << "<path id=\"e" << i << "\" data-id=\"" << xml(edge.id)
            << "\" fill=\"none\" stroke=\"" << edge_stroke(theme, edge.style)
            << "\" stroke-width=\"" << drawing->widths[i] << '"';
        if (pair && !pair->changes[i].empty()) svg << " data-change=\"" << pair->changes[i] << '"';
        if (edge.reporting) svg << " data-reporting-group=\"" << xml(snapshot.nodes[edge.target].id) << '"';
        if (!edge.routing_group.empty()) svg << " data-routing-group=\"" << xml(edge.routing_group)
            << "\" data-routing-kind=\"trunk\"";
        draw_arrow_end(svg, edge.head, edge.style);
        draw_world_path(svg, paths[i]);
        svg << "/>\n";
        if (captions[i]) {
            svg << "<g data-edge-label=\"" << xml(edge.id) << "\">";
            draw_connector_label(svg, edge.label, captions[i]->anchor, theme);
            svg << "</g>\n";
        }
    }
    for (std::size_t i = 0; i < spans.size(); ++i)
        if (boxes.empty() || spans[i].line == SpanLine::Guide)
            draw_span(svg, spans[i], resolved_spans[i], i, theme);
    if (!boxes.empty()) {
        for (std::size_t i = 0; i < boxes.size(); ++i) draw_anchored_box(svg, boxes[i], drawing->boxes[i]);
        for (std::size_t i = 0; i < spans.size(); ++i)
            if (spans[i].line != SpanLine::Guide) draw_span(svg, spans[i], resolved_spans[i], i, theme);
    }
    for (std::size_t i = 0; i < snapshot.nodes.size(); ++i) {
        const auto &node = snapshot.nodes[i];
        svg << "<g id=\"n" << i << "\" data-id=\"" << xml(node.id) << '"';
        if (const auto &drawing = node.drawing) {
            svg << " data-shape=\"" << xml(drawing->shape) << "\">";
            draw_node_path(svg, node, drawing->outline, "outline", drawing->fill, drawing->stroke);
            if (!drawing->detail.empty()) draw_node_path(svg, node, drawing->detail, "detail", "none", drawing->stroke);
        } else {
            svg << "><rect x=\"" << node.position.x << "\" y=\"" << node.position.y << "\" width=\""
                << node.width << "\" height=\"" << node.height << "\" fill=\""
                << (theme.canvas.empty() ? "#eff6ff" : theme.canvas) << "\" stroke=\""
                << (theme.canvas.empty() ? "#2563eb" : theme.frame_stroke) << "\"/>";
        }
        if (!node.marks.empty()) draw_node_marks(svg, node, drawing->marks[i]);
        if (drawing->labels[i]) {
            const auto point = drawing->labels[i]->centre;
            const auto &font = drawing->style;
            const auto emit = [&](const std::string &text, double y) {
                svg << "<text x=\"" << point.x << "\" y=\"" << y
                    << "\" text-anchor=\"middle\" dominant-baseline=\"middle\" font-family=\"" << font.family
                    << "\" font-size=\"" << font.size << '"';
                if (font.weight != 400) svg << " font-weight=\"" << font.weight << '"';
                svg << " fill=\"" << theme.text << "\">" << xml(text) << "</text>";
            };
            const auto &lines = drawing->labels[i]->block.lines;
            if (lines.empty()) emit(node.label, point.y);
            for (const auto &line : lines) emit(line.text, point.y + line.offset_y);
        } else {
            draw_node_texts(svg, node, i, theme);
        }
        svg << "</g>\n";
    }
    svg << "</svg>\n";
    return svg.str();
}

std::shared_ptr<const Snapshot> compare_graphs(const Snapshot &before, const Snapshot &after,
        std::string title, std::string first, std::string second, std::string note) {
    for (const auto *source : {&before, &after}) {
        if (source->diagnostic.code || !source->input || source->nodes.empty() ||
            !source->containers.empty() || !source->input->anchored_boxes.empty() ||
            !source->input->spans.empty() || source->algorithm == "comparison")
            fail(-1, "compare", "", "expected two completed flat graph views");
    }
    for (const auto *copy : {&title, &first, &second, &note})
        if (!valid_text(*copy, 4096, true)) fail(-1, "compare", "", "expected single-line UTF-8 copy");
    const auto &ink = before.theme;
    const auto &other = after.theme;
    if (before.style != after.style || before.spacing != after.spacing ||
        ink.canvas != other.canvas || ink.typeface != other.typeface || ink.text != other.text ||
        ink.frame_fill != other.frame_fill || ink.frame_stroke != other.frame_stroke ||
        ink.connector != other.connector || ink.edge_colours != other.edge_colours)
        fail(-1, "compare", "", "use the same theme, font, connector style and spacing in both panels");

    // Register on the first common ID, then verify the rest. A single
    // translation is safe for both ports and bends. Moving individual nodes
    // here would invalidate the routes that the author actually approved.
    std::map<std::string, const Node *> originals;
    for (const auto &node : before.nodes) originals.emplace(node.id, &node);
    std::optional<Point> delta;
    for (const auto &node : after.nodes) {
        const auto match = originals.find(node.id);
        if (match == originals.end()) continue;
        const Node &reference = *match->second;
        const Point offset{reference.position.x - node.position.x, reference.position.y - node.position.y};
        if ((delta && !near(*delta, offset)) || !near(reference.width, node.width) || !near(reference.height, node.height))
            fail(-1, "compare", node.id, "shared boxes differ. Match widths, heights and relative pins in both views");
        delta = offset;
    }
    if (!delta) fail(-1, "compare", "", "the views need a shared node ID for alignment");
    const double left = std::min(before.minimum.x, after.minimum.x + delta->x);
    const double top = std::min(before.minimum.y, after.minimum.y + delta->y);
    const double width = std::max(before.maximum.x, after.maximum.x + delta->x) - left;
    const double height = std::max(before.maximum.y, after.maximum.y + delta->y) - top;
    Comparison pair{std::move(title), std::move(first), std::move(second), std::move(note),
                    std::max(260.0, width), height, {}, {}};
    auto result = std::make_shared<Snapshot>();
    result->algorithm = "comparison";
    result->profile = "shared-positions";
    auto input = std::make_shared<LayoutInput>();
    input->identity = std::make_shared<Identity>(Identity{next_identity.fetch_add(1)});
    result->input = input;
    auto append = [&](const Snapshot &source, const Snapshot &peer, std::string prefix, Point shift, bool proposed) {
        const auto base = result->nodes.size();
        const auto translate = [&](Point p) { return Point{p.x + shift.x, p.y + shift.y}; };
        for (auto node : source.nodes) {
            node.id = prefix + node.id;
            node.position = translate(node.position);
            node.anchor = translate(node.anchor);
            result->nodes.push_back(std::move(node));
        }
        std::map<std::string, const Edge *> peers;
        for (const auto &edge : peer.edges) peers.emplace(edge.id, &edge);
        for (auto edge : source.edges) {
            const auto match = peers.find(edge.id);
            std::string change;
            if (match == peers.end()) change = proposed ? "added" : "removed";
            else if (source.nodes[edge.source].id != peer.nodes[match->second->source].id ||
                     source.nodes[edge.target].id != peer.nodes[match->second->target].id ||
                     edge.head != match->second->head) change = "changed";
            pair.changes.push_back(std::move(change));
            auto &path = pair.clearance_paths.emplace_back();
            if (edge.requested_clearance) {
                // Clearance is local to this view. Other comparison panels
                // must not affect which curves are safe inside this panel.
                path = connector_path(source, edge, source.style, {});
                for (auto &command : path) {
                    command.end = translate(command.end);
                    if (command.op == 'C') {
                        command.control1 = translate(command.control1);
                        command.control2 = translate(command.control2);
                    }
                }
            }
            edge.id = prefix + edge.id;
            if (!edge.routing_group.empty()) edge.routing_group = prefix + edge.routing_group;
            edge.source += base;
            edge.target += base;
            for (auto &point : edge.points) point = translate(point);
            result->edges.push_back(std::move(edge));
        }
    };
    const Point origin{(pair.panel_width - width) / 2 - left, pair.header() - top};
    append(before, after, "before.", origin, false);
    append(after, before, "after.", {origin.x + pair.panel_width + 24 + delta->x, origin.y + delta->y}, true);
    serialize(*result, before.style, before.spacing, ink, {}, {}, {}, &pair);
    result->diagnostic.operation = "compare";
    return result;
}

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
    if (!valid_box_dimensions(width, height))
        fail(-1, "add_node", id, "dimensions must be finite and in (0,100000]");
    if (nodes.size() == 128) fail(-1, "add_node", id, "node limit is 128");
    if (object_index(nodes, id) || object_index(containers, id))
        fail(-1, "add_node", id, "duplicate node or container ID");
    advance_revision(*this);
    nodes.push_back({std::move(id), std::move(label), width, height, {}, false, {}, {}});
    has_positions = false;
}
void Document::set_label_lines(const std::string &id, std::string lines) {
    constexpr auto op = "set_label_lines";
    require_open(*this, op);
    auto &node = nodes[find_node(nodes, id, op)];
    auto original = lines;
    std::replace(original.begin(), original.end(), '\n', ' ');
    if (!node.texts.empty() || original != node.label || lines.empty() ||
        lines.front() == '\n' || lines.back() == '\n' || lines.find("\n\n") != std::string::npos ||
        std::count(lines.begin(), lines.end(), '\n') >= 128)
        fail(-1, op, id, "replace spaces in the original label with at most 127 line breaks");
    advance_revision(*this);
    node.wrapped_label = lines == original ? std::string{} : std::move(lines);
}
void Document::add_node_text(const std::string &owner, NodeText run) {
    constexpr auto op = "add_node_text";
    require_open(*this, op);
    auto &node = nodes[find_node(nodes, owner, op)];
    if (!node.wrapped_label.empty()) fail(-1, op, owner, "wrapped labels cannot have custom text runs");
    auto &texts = node.texts;
    if (run.id.empty() || !valid_text(run.id, 256, true) || object_index(texts, run.id))
        fail(-1, op, owner, "invalid or duplicate node text ID");
    if (run.text.empty() || !valid_text(run.text, 4096, true)) fail(-1, op, owner, "invalid single-line text");
    if (!bounded(run.anchor) || run.anchor.x < 0 || run.anchor.x > 1 || run.anchor.y < 0 || run.anchor.y > 1)
        fail(-1, op, owner, "text anchor must lie inside the unit box");
    if (run.align != "start" && run.align != "middle" && run.align != "end") fail(-1, op, owner, "invalid text alignment");
    if (run.style != "normal" && run.style != "heading" && run.style != "underline") fail(-1, op, owner, "invalid text style");
    advance_revision(*this);
    texts.push_back(std::move(run));
}
void Document::add_node_mark(const std::string &owner, NodeMark mark, std::string_view outline) {
    constexpr auto op = "add_node_mark";
    require_open(*this, op);
    auto &marks = nodes[find_node(nodes, owner, op)].marks;
    if (marks.size() == 128) fail(-1, op, owner, "node mark limit is 128");
    if (mark.id.empty() || mark.id.find(':') != std::string::npos ||
        !valid_text(mark.id, 256, true) || object_index(marks, mark.id))
        fail(-1, op, owner, "invalid or duplicate node mark ID");
    if (mark.kind.empty() || !valid_text(mark.kind, 256, true) ||
        mark.label.empty() || !valid_text(mark.label, 4096, true) ||
        mark.unit.empty() || !valid_text(mark.unit, 4096, true))
        fail(-1, op, owner, "invalid node mark kind, label or unit");
    if (!std::isfinite(mark.value) ||
        (mark.share && (!std::isfinite(*mark.share) || *mark.share < 0 || *mark.share > 1)))
        fail(-1, op, owner, "mark needs a finite value and an optional share in [0,1]");
    if (!bounded(mark.anchor) || mark.anchor.x < 0 || mark.anchor.x > 1 || mark.anchor.y < 0 || mark.anchor.y > 1)
        fail(-1, op, owner, "mark anchor must lie inside the unit box");
    const auto paint = [](const std::string &color) { return color == "none" || valid_paint(color); };
    if (!paint(mark.fill) || !paint(mark.stroke)) fail(-1, op, owner, "mark paint must be none or #RRGGBB");
    mark.outline = parse_node_path(outline, owner, "mark", false, op);
    advance_revision(*this);
    marks.push_back(std::move(mark));
}
void Document::set_node_drawing(const std::string &id, std::string shape, std::string_view outline,
    std::string_view detail, std::string fill, std::string stroke) {
    constexpr auto operation = "set_node_drawing";
    require_open(*this, operation);
    auto &drawing = nodes[find_node(nodes, id, operation)].drawing;
    if (shape.empty() || !valid_text(shape, 256, true)) fail(-1, operation, id, "invalid shape identifier");
    if (!valid_paint(fill) || !valid_paint(stroke)) fail(-1, operation, id, "fill and stroke must be #RRGGBB colors");
    auto outline_commands = parse_node_path(outline, id, "outline", false);
    auto detail_commands = parse_node_path(detail, id, "detail", true);
    if (drawing && drawing->shape == shape && drawing->fill == fill && drawing->stroke == stroke &&
        same_node_path(drawing->outline, outline_commands) && same_node_path(drawing->detail, detail_commands)) return;
    auto replacement = std::make_shared<const NodeDrawing>(NodeDrawing{std::move(shape), std::move(fill),
        std::move(stroke), std::move(outline_commands), std::move(detail_commands)});
    advance_revision(*this);
    drawing = std::move(replacement);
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
    containers.push_back({std::move(id), std::move(label), padding, {}, {}, 0, 0, {}});
}
void Document::set_container_extent(const std::string &id, Point origin, double width, double height) {
    constexpr auto operation = "set_container_extent";
    require_open(*this, operation);
    const auto index = object_index(containers, id);
    if (!index) fail(-1, operation, valid_text(id, 256, false) ? id : "", "unknown container ID");
    const Point corner{origin.x + width, origin.y + height};
    if (corner.x <= origin.x || height < container_title_height || !bounded(origin) || !bounded(corner))
        fail(-1, operation, id, "minimum extent must fit the world bounds and include the title band");
    auto &previous = containers[*index].minimum_extent;
    if (previous && previous->origin.x == origin.x && previous->origin.y == origin.y &&
        previous->width == width && previous->height == height) return;
    advance_revision(*this);
    previous = Container::Extent{origin, width, height};
}
void Document::add_port(const std::string &owner, std::string name, std::string_view side, double fraction) {
    constexpr auto operation = "add_port";
    require_open(*this, operation);
    const auto frame = object_index(containers, owner);
    const auto node = object_index(nodes, owner);
    if (!frame && !node)
        fail(-1, operation, valid_text(owner, 256, false) ? owner : "", "unknown node or container ID");
    if (name.empty() || !valid_text(name, 256, false)) fail(-1, operation, owner, "invalid port name");
    if (!std::isfinite(fraction) || fraction < 0 || fraction > 1)
        fail(-1, operation, owner, "port fraction must be finite and in [0,1]");
    auto &ports = frame ? containers[*frame].ports : nodes[*node].ports;
    if (object_index(ports, name)) fail(-1, operation, owner, "duplicate port name '" + name + "'");
    for (const auto &[valid_side, value] : port_sides) {
        if (side == valid_side) {
            advance_revision(*this);
            ports.push_back({std::move(name), value, fraction});
            return;
        }
    }
    fail(-1, operation, owner, "unknown port side (use west, east, north or south)");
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
    add_edge(std::move(id), std::move(source), std::move(source_port), std::move(target), std::move(target_port), false);
}
void Document::add_reporting_edge(std::string id, std::string report, std::string manager) {
    add_edge(std::move(id), std::move(report), "manager", std::move(manager), "reports", true);
}
void Document::add_trunk(std::string id, const std::vector<std::string> &members) {
    constexpr auto operation = "add_trunk";
    require_open(*this, operation);
    if (id.empty() || !valid_text(id, 256, false)) fail(-1, operation, "", "invalid trunk group ID");
    if (members.size() < 2 || members.size() > 256)
        fail(-1, operation, id, "trunk requires between 2 and 256 edges");
    if (std::any_of(edges.begin(), edges.end(), [&](const Edge &edge) { return edge.routing_group == id; }))
        fail(-1, operation, id, "duplicate trunk group ID");
    std::vector<std::size_t> indices;
    for (const auto &member : members) {
        const auto index = object_index(edges, member);
        if (!index) fail(-1, operation, id, "unknown edge '" + member + "'");
        if (std::find(indices.begin(), indices.end(), *index) != indices.end())
            fail(-1, operation, id, "duplicate trunk member '" + member + "'");
        const auto &edge = edges[*index];
        if (edge.reporting || !edge.routing_group.empty())
            fail(-1, operation, id, "edge '" + member + "' already belongs to a routing group");
        if (edge.requested_clearance)
            fail(-1, operation, id, "edge '" + member + "' has a clearance request");
        if (!indices.empty()) {
            const auto &first = edges[indices.front()];
            if (edge.source != first.source || edge.source_frame != first.source_frame ||
                edge.source_port != first.source_port)
                fail(-1, operation, id, "trunk members must share the same directed source and source port");
        }
        for (const auto previous : indices)
            if (edge.target == edges[previous].target && edge.target_frame == edges[previous].target_frame)
                fail(-1, operation, id, "trunk members must have distinct targets");
        indices.push_back(*index);
    }
    advance_revision(*this);
    for (const auto index : indices) edges[index].routing_group = id;
}
void Document::add_edge(std::string id, std::string source, std::string source_port,
                        std::string target, std::string target_port, bool reporting) {
    const auto operation = reporting ? "add_reporting_edge" : "add_edge";
    require_open(*this, operation);
    if (id.empty() || !valid_text(id, 256, false)) fail(-1, operation, "", "invalid edge ID");
    if (edges.size() == 256) fail(-1, operation, id, "edge limit is 256");
    if (object_index(edges, id)) fail(-1, operation, id, "duplicate edge ID");
    if (object_index(spans_, id)) fail(-1, operation, id, "ID is already used by a span");
    if (object_index(anchored_boxes_, id)) fail(-1, operation, id, "ID is already used by an anchored box");
    if (!valid_text(source, 256, false) || !valid_text(target, 256, false)) fail(-1, operation, id, "invalid endpoint ID");
    const auto find_endpoint = [&](const std::string &owner, const std::string &port) {
        if (const auto frame = object_index(containers, owner)) {
            if (!object_index(containers[*frame].ports, port))
                fail(-1, operation, id, "unknown port on container '" + owner + "'");
            return std::pair{*frame, true};
        }
        if (const auto node = object_index(nodes, owner)) {
            if (!object_index(nodes[*node].ports, port))
                fail(-1, operation, id, "unknown port on node '" + owner + "'");
            return std::pair{*node, false};
        }
        fail(-1, operation, owner, "unknown node or container ID");
    };
    const auto [source_index, source_frame] = find_endpoint(source, source_port);
    const auto [target_index, target_frame] = find_endpoint(target, target_port);
    if (source_frame == target_frame && source_index == target_index)
        fail(-1, operation, id, "self-edges are not supported in this slice");
    if (reporting) {
        if (source_frame || target_frame) fail(-1, operation, id, "reporting requires two nodes");
        const auto &source_ports = nodes[source_index].ports;
        const auto &target_ports = nodes[target_index].ports;
        if (source_ports[object_index(source_ports, source_port).value()].side != PortSide::North ||
            target_ports[object_index(target_ports, target_port).value()].side != PortSide::South)
            fail(-1, operation, id, "reporting requires a north manager port and a south reports port");
        if (std::any_of(edges.begin(), edges.end(), [report = source_index](const Edge &edge) {
            return edge.reporting && edge.source == report;
        })) fail(-1, operation, id, "report already has a primary manager");
    }
    advance_revision(*this);
    edges.push_back({std::move(id), std::move(source_port), std::move(target_port),
                     source_index, target_index, {}, source_frame, target_frame,
                     reporting ? ArrowHead::None : ArrowHead::Filled, reporting, {}});
}
void Document::rebind_edge(const std::string &id, std::string source_port, std::string target_port) {
    constexpr auto operation = "rebind_edge";
    require_open(*this, operation);
    if (id.empty() || !valid_text(id, 256, false)) fail(-1, operation, "", "invalid edge ID");
    const auto index = object_index(edges, id);
    if (!index) fail(-1, operation, id, "unknown edge ID");
    if (source_port.empty() && target_port.empty())
        fail(-1, operation, id, "specify a source or target port");
    auto &edge = edges[*index];
    const auto &source_ports = edge.source_frame ? containers[edge.source].ports : nodes[edge.source].ports;
    const auto &target_ports = edge.target_frame ? containers[edge.target].ports : nodes[edge.target].ports;
    const auto validate = [&](const std::string &port, const std::vector<Port> &ports, const char *end) {
        if (!port.empty() && (!valid_text(port, 256, false) || !object_index(ports, port)))
            fail(-1, operation, id, std::string("unknown port on ") + end + " endpoint");
    };
    validate(source_port, source_ports, "source");
    validate(target_port, target_ports, "target");
    const bool change_source = !source_port.empty() && source_port != edge.source_port;
    const bool change_target = !target_port.empty() && target_port != edge.target_port;
    if (!change_source && !change_target) return;
    if (edge.reporting) fail(-1, operation, id, "reporting edge requires its manager and reports port bindings");
    if (change_source && !edge.routing_group.empty())
        fail(-1, operation, id, "trunk edge requires its shared source port binding");
    advance_revision(*this);
    if (change_source) edge.source_port.swap(source_port);
    if (change_target) edge.target_port.swap(target_port);
}
void Document::set_edge_head(const std::string &id, std::string_view head) {
    constexpr auto operation = "set_edge_head";
    require_open(*this, operation);
    if (id.empty() || !valid_text(id, 256, false)) fail(-1, operation, "", "invalid edge ID");
    const auto index = object_index(edges, id);
    if (!index) fail(-1, operation, id, "unknown edge ID");
    const auto value = parse_arrow_head(head, operation, id);
    auto &edge = edges[*index];
    if (edge.head == value) return;
    if (edge.reporting) fail(-1, operation, id, "reporting edge requires no arrowhead");
    advance_revision(*this);
    edge.head = value;
}
void Document::set_edge_label(const std::string &id, std::string label) {
    constexpr auto operation = "set_edge_label";
    require_open(*this, operation);
    const auto index = object_index(edges, id);
    if (!index) fail(-1, operation, id, "unknown edge ID");
    if (!valid_text(label, 4096, true)) fail(-1, operation, id, "invalid single-line UTF-8 label");
    auto &edge = edges[*index];
    if (edge.label == label) return;
    advance_revision(*this);
    edge.label.swap(label);
}
void Document::set_edge_style(const std::string &id, std::string_view style) {
    constexpr auto operation = "set_edge_style";
    require_open(*this, operation);
    if (id.empty() || !valid_text(id, 256, false)) fail(-1, operation, "", "invalid edge ID");
    const auto index = object_index(edges, id);
    if (!index) fail(-1, operation, id, "unknown edge ID");
    const auto match = std::find(edge_style_names.begin(), edge_style_names.end(), style);
    if (match == edge_style_names.end())
        fail(-1, operation, id, "unknown edge style (use default, accent, muted or warning)");
    const auto value = static_cast<EdgeStyle>(match - edge_style_names.begin());
    auto &edge = edges[*index];
    if (edge.style == value) return;
    advance_revision(*this);
    edge.style = value;
}
void Document::set_edge_clearance(const std::string &id, double points) {
    constexpr auto operation = "set_edge_clearance";
    require_open(*this, operation);
    const auto index = object_index(edges, id);
    if (!index) fail(-1, operation, id, "unknown edge ID");
    if (!std::isfinite(points) || points < clearance || points > edge_clearance_limit)
        fail(-1, operation, id, "edge clearance must be between 8 and 512 points");
    auto &edge = edges[*index];
    if (!edge.node_only() || edge.reporting || !edge.routing_group.empty())
        fail(-1, operation, id, "clearance requires an ordinary edge between nodes");
    if (edge.requested_clearance == points) return;
    advance_revision(*this);
    edge.requested_clearance = points;
}
void Document::add_span(std::string id, const std::string &source, Point source_offset,
    const std::string &target, Point target_offset, std::string label,
    std::string_view line, std::string_view head) {
    add_span(std::move(id), source, source_offset, target, target_offset, std::move(label), line, head, std::nullopt);
}
void Document::add_loop_span(std::string id, const std::string &owner, Point source_offset, Point target_offset,
    double reach, std::string label, std::string_view line, std::string_view head) {
    add_span(std::move(id), owner, source_offset, owner, target_offset, std::move(label), line, head, reach);
}
void Document::add_span(std::string id, const std::string &source, Point source_offset,
    const std::string &target, Point target_offset, std::string label, std::string_view line,
    std::string_view head, std::optional<double> loop_reach) {
    const auto operation = loop_reach ? "add_loop_span" : "add_span";
    require_open(*this, operation);
    if (id.empty() || !valid_text(id, 256, false)) fail(-1, operation, "", "invalid span ID");
    if (spans_.size() >= span_limit) fail(-1, operation, id, "span limit is 256");
    if (object_index(spans_, id)) fail(-1, operation, id, "duplicate span ID");
    if (object_index(edges, id)) fail(-1, operation, id, "ID is already used by an edge");
    if (object_index(anchored_boxes_, id)) fail(-1, operation, id, "ID is already used by an anchored box");
    if (!valid_text(label, 4096, true)) fail(-1, operation, id, "invalid span label");
    if (!bounded(source_offset) || !bounded(target_offset))
        fail(-1, operation, id, "span offsets must be finite and within the world limit");
    auto line_style = SpanLine::Solid;
    if (line == "dashed") line_style = SpanLine::Dashed;
    else if (line == "guide") line_style = SpanLine::Guide;
    else if (line != "solid") fail(-1, operation, id, "unknown line style (use solid, dashed or guide)");
    const auto head_style = parse_arrow_head(head, operation, id);
    const auto source_index = find_node(nodes, source, operation);
    const auto target_index = loop_reach ? source_index : find_node(nodes, target, operation);
    if (loop_reach) {
        if (!std::isfinite(*loop_reach) || *loop_reach <= 0 || *loop_reach > position_limit)
            fail(-1, operation, id, "loop reach must be finite, positive and within the world limit");
        if (near(source_offset.y, target_offset.y))
            fail(-1, operation, id, "loop endpoints must have different y offsets");
        const auto rightmost = std::max(source_offset.x, target_offset.x);
        const auto outer = rightmost + *loop_reach;
        if (outer > position_limit || outer <= rightmost)
            fail(-1, operation, id, "loop turn must extend right and stay within the world limit");
    } else if (source_index == target_index && near(source_offset, target_offset)) {
        fail(-1, operation, id, "span endpoints on the same node coincide");
    }
    advance_revision(*this);
    spans_.push_back({std::move(id), std::move(label), source_index, target_index,
        source_offset, target_offset, line_style, head_style, loop_reach, default_span_stroke_width(line_style)});
}
void Document::set_span_style(const std::string &id, std::string_view style, std::string_view axis_name) {
    constexpr auto operation = "set_span_style";
    require_open(*this, operation);
    if (id.empty() || !valid_text(id, 256, false)) fail(-1, operation, "", "invalid span ID");
    const auto index = object_index(spans_, id);
    if (!index) fail(-1, operation, id, "unknown span ID");
    auto &span = spans_[*index];
    if (span.loop_reach) fail(-1, operation, id, "loop span has a fixed path");
    const auto found = std::find_if(std::begin(span_styles), std::end(span_styles),
        [style](const auto &entry) { return entry.first == style; });
    if (found == std::end(span_styles))
        fail(-1, operation, id, "unknown span style (use straight, elbow or curved)");
    if (axis_name != "horizontal" && axis_name != "vertical")
        fail(-1, operation, id, "unknown span axis (use horizontal or vertical)");
    const auto axis = axis_name == "horizontal" ? Axis::X : Axis::Y;
    const auto value = found->second;
    if (span.appearance && span.appearance->style == value && span.appearance->axis == axis) return;
    advance_revision(*this);
    span.appearance = SpanAppearance{value, axis};
}
void Document::set_span_caption_offset(const std::string &id, Point offset) {
    constexpr auto operation = "set_span_caption_offset";
    require_open(*this, operation);
    if (id.empty() || !valid_text(id, 256, false)) fail(-1, operation, "", "invalid span ID");
    const auto index = object_index(spans_, id);
    if (!index) fail(-1, operation, id, "unknown span ID");
    if (!bounded(offset))
        fail(-1, operation, id, "caption offset must be finite and within the world limit");
    auto &previous = spans_[*index].caption_offset;
    if (previous && previous->x == offset.x && previous->y == offset.y) return;
    advance_revision(*this);
    previous = offset;
}
void Document::set_span_stroke_width(const std::string &id, double width) {
    constexpr auto operation = "set_span_stroke_width";
    require_open(*this, operation);
    if (id.empty() || !valid_text(id, 256, false)) fail(-1, operation, "", "invalid span ID");
    const auto index = object_index(spans_, id);
    if (!index) fail(-1, operation, id, "unknown span ID");
    if (!std::isfinite(width) || width <= 0 || width > span_stroke_width_limit)
        fail(-1, operation, id, "stroke width must be finite and in (0,1000] pt");
    auto &previous = spans_[*index].stroke_width;
    if (previous == width) return;
    advance_revision(*this);
    previous = width;
}
void Document::add_anchored_box(std::string id, const std::string &owner, Point offset, double width,
    double height, std::string fill, std::string stroke) {
    constexpr auto operation = "add_anchored_box";
    require_open(*this, operation);
    if (id.empty() || !valid_text(id, 256, false)) fail(-1, operation, "", "invalid anchored box ID");
    if (anchored_boxes_.size() >= anchored_box_limit) fail(-1, operation, id, "anchored box limit is 256");
    if (object_index(anchored_boxes_, id)) fail(-1, operation, id, "duplicate anchored box ID");
    if (object_index(edges, id)) fail(-1, operation, id, "ID is already used by an edge");
    if (object_index(spans_, id)) fail(-1, operation, id, "ID is already used by a span");
    if (!valid_box_dimensions(width, height))
        fail(-1, operation, id, "dimensions must be finite and in (0,100000]");
    if (!valid_paint(fill) || !valid_paint(stroke))
        fail(-1, operation, id, "fill and stroke must be #RRGGBB colors");
    const auto owner_index = find_node(nodes, owner, operation);
    AnchoredBox box{std::move(id), std::move(fill), std::move(stroke), owner_index, offset, width, height};
    if (!bounded(offset) || !bounded(box_corner(box, offset)))
        fail(-1, operation, box.id, "anchored box offsets must be finite and within the world limit");
    advance_revision(*this);
    anchored_boxes_.push_back(std::move(box));
}
void Document::close() {
    closed = true; has_positions = false;
    nodes.clear(); containers.clear(); edges.clear(); spans_.clear(); constraints_.clear();
    anchored_boxes_.clear(); axis_relations_.clear(); edge_lengths_.clear(); axis_preferences_.clear();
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
    auto next_containers = containers;
    const auto translate = [&](Node &node) {
        node.position.x += delta.x;
        node.position.y += delta.y;
    };
    if (frame) {
        bool moved = false;
        for (auto &node : next_nodes) {
            if (!is_ancestor(containers, *frame, node.parent)) continue;
            if (((node.pin_mask() & 1) && delta.x != 0) || ((node.pin_mask() & 2) && delta.y != 0))
                fail(-1, operation, id, "container has pinned descendant " + node.id);
            translate(node);
            moved = true;
        }
        for (std::size_t i = 0; i < next_containers.size(); ++i) {
            auto &candidate = next_containers[i];
            if (!candidate.minimum_extent || (i != *frame && !is_ancestor(containers, *frame, candidate.parent)))
                continue;
            candidate.minimum_extent->origin.x += delta.x;
            candidate.minimum_extent->origin.y += delta.y;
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
        } else {
            for (const auto axis : {Axis::X, Axis::Y})
                if ((node.pin_mask() & axis_bit(axis)) && coordinate(delta, axis) != 0)
                    coordinate(node.anchor, axis) = coordinate(node.position, axis);
        }
    }
    validate_nodes(next_nodes, false, operation); // Other pending anchors are enforced by reflow.
    fit_containers(next_nodes, next_containers, false, operation);
    advance_revision(*this);
    nodes.swap(next_nodes);
    containers.swap(next_containers);
}
void Document::pin(const std::string &id, Point anchor) {
    require_open(*this, "pin");
    const auto index = find_node(nodes, id, "pin");
    if (!bounded(anchor)) fail(-1, "pin", id, "invalid or out-of-range anchor");
    if (nodes[index].pinned && nodes[index].anchor.x == anchor.x && nodes[index].anchor.y == anchor.y) return;
    for (std::size_t i = 0; i < nodes.size(); ++i)
        if (i != index && nodes[i].pinned && overlaps(nodes[index], anchor, nodes[i], nodes[i].anchor))
            fail(-1, "pin", id, "pin rectangle overlaps pinned node " + nodes[i].id);
    advance_revision(*this);
    set_pin_mask(nodes[index], 3);
    nodes[index].anchor = anchor;
}
void Document::unpin(const std::string &id) {
    require_open(*this, "unpin");
    auto &node = nodes[find_node(nodes, id, "unpin")];
    if (node.pin_mask()) {
        advance_revision(*this);
        set_pin_mask(node, 0);
    }
}
void Document::pin_axis(const std::string &id, std::string_view axis_name, double anchor) {
    constexpr auto operation = "pin_axis";
    require_open(*this, operation);
    const auto index = find_node(nodes, id, operation);
    const auto axis = parse_axis(axis_name, operation, id);
    if (!std::isfinite(anchor) || std::abs(anchor) > position_limit)
        fail(-1, operation, id, "invalid or out-of-range anchor");
    auto &node = nodes[index];
    const auto bit = axis_bit(axis), mask = node.pin_mask() | bit;
    if ((node.pin_mask() & bit) && coordinate(node.anchor, axis) == anchor) return;
    auto point = node.anchor;
    coordinate(point, axis) = anchor;
    if (mask == 3) {
        for (std::size_t i = 0; i < nodes.size(); ++i)
            if (i != index && nodes[i].pinned && overlaps(node, point, nodes[i], nodes[i].anchor))
                fail(-1, operation, id, "pin rectangle overlaps pinned node " + nodes[i].id);
    }
    advance_revision(*this);
    set_pin_mask(node, mask);
    node.anchor = point;
}
void Document::unpin_axis(const std::string &id, std::string_view axis_name) {
    constexpr auto operation = "unpin_axis";
    require_open(*this, operation);
    auto &node = nodes[find_node(nodes, id, operation)];
    const auto bit = axis_bit(parse_axis(axis_name, operation, id));
    if (node.pin_mask() & bit) {
        advance_revision(*this);
        set_pin_mask(node, node.pin_mask() & ~bit);
    }
}
void Document::check_constraint_id(const std::string &id, const char *operation) const {
    if (id.empty() || !valid_text(id, 256, false)) fail(-1, operation, "", "invalid constraint ID");
    if (constraints_.size() + axis_relations_.size() + edge_lengths_.size() == 256)
        fail(-1, operation, id, "constraint limit is 256");
    if (object_index(constraints_, id) || object_index(axis_relations_, id) || object_index(edge_lengths_, id))
        fail(-1, operation, id, "duplicate constraint ID");
}
void Document::add_above(std::string id, std::string upper, std::string lower, double gap) {
    constexpr auto operation = "add_above";
    require_open(*this, operation);
    check_constraint_id(id, operation);
    if (!std::isfinite(gap) || gap < 0) fail(-1, operation, id, "gap must be finite and nonnegative");
    const auto upper_index = find_node(nodes, upper, operation), lower_index = find_node(nodes, lower, operation);
    if (upper_index == lower_index) fail(-1, operation, id, "above requires two distinct nodes");
    advance_revision(*this);
    constraints_.push_back({std::move(id), upper_index, lower_index, gap});
}
void Document::add_axis_relation(std::string id, std::string_view axis_name, const std::string &first,
    const std::string &second, std::optional<double> gap, const char *operation) {
    require_open(*this, operation);
    check_constraint_id(id, operation);
    const auto axis = parse_axis(axis_name, operation, id);
    const auto a = find_node(nodes, first, operation), b = find_node(nodes, second, operation);
    if (a == b) fail(-1, operation, id, "constraint requires two distinct nodes");
    if (gap && (!std::isfinite(*gap) || *gap < 0)) fail(-1, operation, id, "gap must be finite and nonnegative");
    advance_revision(*this);
    axis_relations_.push_back({std::move(id), axis, a, b, gap});
}
void Document::add_alignment(std::string id, std::string_view axis, const std::string &first, const std::string &second) {
    add_axis_relation(std::move(id), axis, first, second, std::nullopt, "add_alignment");
}
void Document::add_separation(std::string id, std::string_view axis, const std::string &first,
    const std::string &second, double gap) {
    add_axis_relation(std::move(id), axis, first, second, gap, "add_separation");
}
void Document::add_edge_length(std::string id, const std::string &edge_id, double length, double weight) {
    constexpr auto operation = "add_edge_length";
    require_open(*this, operation);
    check_constraint_id(id, operation);
    const auto edge = object_index(edges, edge_id);
    if (!edge) fail(-1, operation, id, "unknown edge ID");
    if (edges[*edge].source_frame || edges[*edge].target_frame)
        fail(-6, operation, id, "edge lengths require a node-to-node edge");
    if (!std::isfinite(length) || length < 0 || !std::isfinite(weight) || weight < 0)
        fail(-1, operation, id, "length and weight must be finite and nonnegative");
    advance_revision(*this);
    edge_lengths_.push_back({std::move(id), *edge, length, weight});
}
void Document::set_movement_weight(const std::string &id, double weight) {
    constexpr auto operation = "set_movement_weight";
    require_open(*this, operation);
    auto &node = nodes[find_node(nodes, id, operation)];
    if (!std::isfinite(weight) || weight <= 0) fail(-1, operation, id, "movement weight must be finite and positive");
    if (node.movement_weight == weight) return;
    advance_revision(*this);
    node.movement_weight = weight;
}
void Document::prefer_axis(const std::string &id, std::string_view axis_name, double target, double weight) {
    constexpr auto operation = "prefer_axis";
    require_open(*this, operation);
    const auto node = find_node(nodes, id, operation);
    const auto axis = parse_axis(axis_name, operation, id);
    if (!std::isfinite(target) || std::abs(target) > position_limit)
        fail(-1, operation, id, "invalid or out-of-range preference target");
    if (!std::isfinite(weight) || weight < 0)
        fail(-1, operation, id, "preference weight must be finite and nonnegative");
    if (axis_preferences_.size() == 256) fail(-1, operation, id, "preference limit is 256 axes");
    advance_revision(*this);
    axis_preferences_.push_back({node, axis, target, weight});
}
void Document::remove_constraint(const std::string &id) {
    constexpr auto operation = "remove_constraint";
    require_open(*this, operation);
    if (id.empty() || !valid_text(id, 256, false)) fail(-1, operation, "", "invalid constraint ID");
    const auto remove = [&](auto &constraints) {
        const auto found = object_index(constraints, id);
        if (!found) return false;
        advance_revision(*this);
        constraints.erase(constraints.begin() + *found);
        return true;
    };
    if (!remove(constraints_) && !remove(axis_relations_) && !remove(edge_lengths_))
        fail(-1, operation, id, "unknown constraint ID");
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
void Document::set_theme(Theme value) {
    constexpr auto operation = "set_theme";
    require_open(*this, operation);
    if (!valid_paint(value.canvas) || !valid_paint(value.frame_fill) || !valid_paint(value.frame_stroke) ||
        !valid_paint(value.connector) || !valid_paint(value.text))
        fail(-1, operation, "", "each theme colour must be #RRGGBB");
    value.typeface = theme_.typeface;
    value.edge_colours = theme_.edge_colours;
    theme_ = std::move(value);
}
void Document::set_edge_palette(std::array<std::string, 3> colours) {
    constexpr auto operation = "set_edge_palette";
    require_open(*this, operation);
    if (!std::all_of(colours.begin(), colours.end(), valid_paint))
        fail(-1, operation, "", "each edge palette colour must be #RRGGBB");
    theme_.edge_colours = std::move(colours);
}
double Document::label_width(const std::string &label) const {
    require_open(*this, "label_width");
    if (!valid_text(label, 4096, true)) fail(-1, "label_width", "", "invalid node label");
    return measure_text(label_style(theme_), label).centred_width();
}
double Document::label_height(const std::string &lines) const {
    require_open(*this, "label_height");
    if (!valid_text(lines, 4096, false)) fail(-1, "label_height", "", "invalid UTF-8 label");
    return measure_block(label_style(theme_), lines).metrics.centred_height();
}
namespace {
struct Typeface { const char *family, *fallback; bool bundled; };
constexpr Typeface typefaces[] = {
    {"IBM Plex Sans","sans-serif",true}, {"IBM Plex Sans Condensed","sans-serif",true},
    {"IBM Plex Serif","serif",true}, {"IBM Plex Mono","monospace",true},
    {"Arial","sans-serif",false}, {"Verdana","sans-serif",false}, {"Tahoma","sans-serif",false},
    {"Trebuchet MS","sans-serif",false}, {"Georgia","serif",false},
    {"Times New Roman","serif",false}, {"Courier New","monospace",false},
    {"Helvetica","sans-serif",false}, {"Times","serif",false}, {"Menlo","monospace",false}
};
std::string resolve_face(const Typeface &face) {
    auto probe = measure_text({face.family, 12, 400}, "Aa09");
    return probe.faces.empty() ? std::string{} : probe.faces.front();
}
}
std::string Document::fonts() const {
    require_open(*this, "fonts");
    std::ostringstream out;
    out << R"({"default":"IBM Plex Sans","system":true,"families":[)";
    for (const auto &face : typefaces) {
        if (&face != typefaces) out << ',';
        const auto resolved = resolve_face(face);
        out << "{\"name\":" << json(face.family) << ",\"source\":\"" << (face.bundled ? "bundle" : "host")
            << "\",\"resolved\":" << json(resolved) << ",\"available\":" << (resolved == face.family ? "true" : "false") << '}';
    }
    out << "]}";
    return out.str();
}
std::string Document::sample_ink(const std::string &svg) const {
    require_open(*this, "sample_ink");
    return sample_publication(svg);
}
void Document::set_typeface(std::string_view family) {
    require_open(*this, "set_typeface");
    if (family == "system") { theme_.typeface.clear(); return; }
    for (const auto &face : typefaces) {
        if (family != face.family) continue;
        if (resolve_face(face) != family)
            fail(-1, "set_typeface", std::string(family), "font unavailable, choose an available family with crexx-diagram fonts");
        theme_.typeface = std::string(face.family) + "," + face.fallback;
        return;
    }
    fail(-1, "set_typeface", "", "use system or a family listed by crexx-diagram fonts");
}
void Document::set_connector_spacing(std::string_view mode) {
    constexpr auto operation = "set_connector_spacing";
    require_open(*this, operation);
    for (const auto &preset : connector_spacing_presets) {
        if (mode == preset.name) {
            connector_spacing_ = preset.mode;
            return;
        }
    }
    fail(-1, operation, "", "unknown connector spacing (use compact or adaptive)");
}
std::shared_ptr<const LayoutInput> Document::capture(Settings settings) const {
    require_open(*this, "capture");
    if (settings.seed < 1 || settings.seed > 2147483647) fail(-1, "capture", "", "seed is outside 1..2147483647");
    auto input = std::make_shared<LayoutInput>();
    input->caption_family = caption_style(theme_).family;
    input->identity = identity; input->revision = revision; input->settings = settings;
    input->has_previous = has_positions; input->nodes = nodes; input->edges = edges;
    input->spans = spans_;
    input->anchored_boxes = anchored_boxes_;
    input->containers = containers;
    input->constraints = constraints_;
    input->axis_relations = axis_relations_;
    input->edge_lengths = edge_lengths_;
    input->axis_preferences = axis_preferences_;
    input->has_cycles = cyclic(*input);
    return input;
}
void Document::commit_edit(Document &candidate) noexcept {
    nodes.swap(candidate.nodes); containers.swap(candidate.containers); edges.swap(candidate.edges);
    spans_.swap(candidate.spans_);
    anchored_boxes_.swap(candidate.anchored_boxes_);
    constraints_.swap(candidate.constraints_);
    axis_relations_.swap(candidate.axis_relations_);
    edge_lengths_.swap(candidate.edge_lengths_);
    axis_preferences_.swap(candidate.axis_preferences_);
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
        for (const auto &node : input->nodes)
            if (node.axis_pins) fail(-6, "position", node.id, "native placement does not support per-axis pins");
        if (!input->axis_relations.empty())
            fail(-6, "position", input->axis_relations.front().id,
                "native placement does not solve alignment or separation; refine resolved geometry");
        if (!input->axis_preferences.empty())
            fail(-6, "position", input->nodes[input->axis_preferences.front().node].id,
                "native placement does not apply axis preferences; use layout_view or refine resolved geometry");
        for (const auto &spring : input->edge_lengths)
            if (spring.weight > 0) fail(-6, "position", spring.id,
                "native placement does not apply preferred edge lengths; refine resolved geometry");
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

        if (uses_general_refinement(*input)) {
            solve_refinement(*input, candidate->points, preferred_position_name, &preference, selected);
        } else {
            const auto component = AboveRelations(*input).solve(candidate->points, preferred_position_name, selected);
            auto baseline = input->nodes;
            for (std::size_t i = 0; i < baseline.size(); ++i) baseline[i].position = candidate->points[i];
            validate_nodes(baseline, true, preferred_position_name, input.get());
            apply_preference(baseline, component, selected, preference, candidate->points);
        }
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
    validate_axis_relations(result->nodes, *input, operation);
    fit_containers(result->nodes, result->containers, true, operation);
    const auto spans = resolve_spans(*result, operation);
    const auto box_origins = resolve_anchored_boxes(*result, operation);
    result->diagnostic = positions.diagnostic;
    const auto &spacing = connector_spacing_preset(document.connector_spacing());
    route(*result, spacing.ideal_distance);
    serialize(*result, document.connector_style(), spacing.name, document.theme(), positions.preference(), spans,
        box_origins);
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
std::shared_ptr<const Snapshot> layout_view(const Document &document, const std::string &engine, Settings settings) {
    constexpr auto operation = "layout_view";
    if (engine != "dot" && engine != "neato") fail(-6, operation, engine, "use dot or neato placement");
    settings.use_previous = false;
    auto input = document.capture(settings);
    const bool pins = std::any_of(input->nodes.begin(), input->nodes.end(), [](const Node &node) {
        return node.pin_mask() != 0;
    });
    if (!pins && input->constraints.empty() && !uses_general_refinement(*input))
        return finish_result(document, input, *position(input, engine), operation);

    // The selected engine proposes a fresh starting point. The shared solver
    // resolves the authored goals and constraints together before any routing.
    auto seed_input = std::make_shared<LayoutInput>(*input);
    seed_input->has_previous = false;
    for (auto &node : seed_input->nodes) set_pin_mask(node, 0);
    seed_input->constraints.clear();
    seed_input->axis_relations.clear();
    seed_input->edge_lengths.clear();
    seed_input->axis_preferences.clear();
    auto baseline = position(seed_input, engine);
    if (baseline->diagnostic.code) throw Error(baseline->diagnostic);
    Positions candidate(input, engine, baseline->capabilities | 4);
    candidate.profile = baseline->profile + "+refinement";
    candidate.points = std::move(baseline->points);
    candidate.assigned = std::move(baseline->assigned);
    solve_refinement(*input, candidate.points, operation);
    return finish_result(document, input, candidate, operation);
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
    if (uses_general_refinement(*input)) solve_refinement(*input, candidate.points, "refine");
    else AboveRelations(*input).solve(candidate.points, "refine");
    return finish_result(document, input, candidate, "refine");
}
std::shared_ptr<const Snapshot> failed_result(Diagnostic diagnostic) {
    auto result = std::make_shared<Snapshot>();
    result->diagnostic = std::move(diagnostic);
    return result;
}
} // namespace diagram
