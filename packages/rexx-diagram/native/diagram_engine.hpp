/* cREXX License (MIT). Native diagram model and owned snapshots. */
#pragma once

#include <array>
#include <memory>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace diagram {
inline constexpr double geometry_epsilon = 1e-6;
inline constexpr double position_limit = 100000000;
inline constexpr double clearance = 8;
inline constexpr char preferred_position_name[] = "preferred-position";
inline constexpr int preferred_position_capabilities = 7;
inline constexpr std::size_t node_drawing_path_limit = 4096;

struct Diagnostic {
    int code = 0;
    std::string operation, object_id, message;
};
class Error : public std::runtime_error {
public:
    Diagnostic diagnostic;
    explicit Error(Diagnostic value);
};
struct Point { double x = 0, y = 0; };
struct Preference { std::string node; Point target; double weight; };
enum class Axis { X, Y };
inline unsigned axis_bit(Axis axis) { return axis == Axis::X ? 1u : 2u; }
inline double &coordinate(Point &point, Axis axis) { return axis == Axis::X ? point.x : point.y; }
inline double coordinate(const Point &point, Axis axis) { return axis == Axis::X ? point.x : point.y; }
enum class ConnectorStyle { Square, Rounded, Flowing };
enum class ConnectorSpacing { Compact, Adaptive };
enum class EdgeStyle { Default, Accent, Muted, Warning };
enum class ArrowHead { None, Filled, Open };
enum class SpanLine { Solid, Dashed, Guide };
enum class SpanStyle { Straight, Elbow, Curved };
struct SpanAppearance {
    SpanStyle style;
    Axis axis;
};
struct PathCommand {
    char op;
    Point end, control1, control2;
};
struct NodeDrawing {
    std::string shape, fill, stroke;
    std::vector<PathCommand> outline, detail;
};
struct NodeText {
    std::string id, text, align, style;
    Point anchor;
};
struct NodeMark {
    std::string id, kind, label, unit, fill, stroke;
    double value;
    std::optional<double> share;
    Point anchor;
    std::vector<PathCommand> outline;
};
enum class PortSide { West, East, North, South };
struct Port {
    std::string id;
    PortSide side;
    double fraction;
};
struct Node {
    std::string id, label;
    double width = 0, height = 0;
    Point position;
    bool pinned = false;
    Point anchor;
    std::optional<std::size_t> parent;
    unsigned axis_pins = 0;
    double movement_weight = 1;
    std::shared_ptr<const NodeDrawing> drawing{};
    std::vector<Port> ports{{"west", PortSide::West, 0.5}, {"east", PortSide::East, 0.5}};
    std::vector<NodeText> texts{};
    std::vector<NodeMark> marks{};
    std::string wrapped_label{};
    unsigned pin_mask() const noexcept { return pinned ? 3u : axis_pins; }
};
struct Container {
    struct Extent {
        Point origin;
        double width, height;
    };
    std::string id, label;
    double padding;
    std::optional<std::size_t> parent;
    // The fitted bounds include both the children and any explicit minimum.
    Point position;
    double width = 0, height = 0;
    std::vector<Port> ports;
    std::optional<Extent> minimum_extent{};
};
struct Edge {
    std::string id, source_port, target_port;
    std::size_t source = 0, target = 0;
    std::vector<Point> points;
    // Use the container index for a frame endpoint and the node index otherwise.
    bool source_frame = false, target_frame = false;
    ArrowHead head = ArrowHead::Filled;
    bool reporting = false;
    // Explicit directed fan-out membership; coincident strokes alone never create a trunk.
    std::string routing_group{};
    std::string label{};
    EdgeStyle style = EdgeStyle::Default;
    // Optional centreline clearance from unrelated node bounds, in world points.
    std::optional<double> requested_clearance{};
    bool node_only() const noexcept { return !source_frame && !target_frame; }
    bool has_node_endpoint(std::size_t node) const noexcept {
        return (!source_frame && source == node) || (!target_frame && target == node);
    }
};
struct Span {
    std::string id, label;
    std::size_t source, target;
    Point source_offset, target_offset;
    SpanLine line;
    ArrowHead head;
    std::optional<double> loop_reach;
    double stroke_width;
    std::optional<SpanAppearance> appearance{};
    std::optional<Point> caption_offset{};
};
struct AnchoredBox {
    std::string id, fill, stroke;
    std::size_t owner;
    Point offset;
    double width, height;
};
struct AboveConstraint {
    std::string id;
    std::size_t upper, lower;
    double gap;
};
struct AxisRelation {
    std::string id;
    Axis axis;
    std::size_t first, second;
    std::optional<double> gap; // An empty gap aligns centres; otherwise separate the ordered edges.
};
struct EdgeLength {
    std::string id;
    std::size_t edge;
    double length, weight;
};
struct AxisPreference {
    std::size_t node;
    Axis axis;
    double target, weight;
};
struct Settings { std::int64_t seed = 1; bool use_previous = false; };
struct Identity { std::uint64_t number; };
struct LayoutInput {
    std::string caption_family;
    std::shared_ptr<const Identity> identity;
    std::int64_t revision = 0;
    Settings settings;
    bool has_previous = false, has_cycles = false;
    std::vector<Node> nodes;
    std::vector<Container> containers;
    std::vector<Edge> edges;
    std::vector<Span> spans;
    std::vector<AnchoredBox> anchored_boxes;
    std::vector<AboveConstraint> constraints;
    std::vector<AxisRelation> axis_relations;
    std::vector<EdgeLength> edge_lengths;
    std::vector<AxisPreference> axis_preferences;
};
struct Positions {
    std::shared_ptr<const LayoutInput> input;
    std::string algorithm;
    std::string profile;
    int capabilities = 0;
    Diagnostic diagnostic;
    std::vector<Point> points;
    std::vector<bool> assigned;
    Positions(std::shared_ptr<const LayoutInput> source, std::string name, int flags);
    void set(const std::string &id, Point point);
    void reject(std::string id, std::string message);
    const std::optional<Preference> &preference() const noexcept { return preference_; }

private:
    std::optional<Preference> preference_;
    friend std::shared_ptr<Positions> preferred_position(std::shared_ptr<const LayoutInput> input,
        const Preference &preference);
};
struct Theme {
    std::string canvas, frame_fill = "#f1f5f9", frame_stroke = "#64748b",
        connector = "#475569", text = "#0f172a";
    std::string typeface = "";
    // Colours for accent, muted and warning edges. Default edges use connector.
    std::array<std::string, 3> edge_colours{"#1d4ed8", "#64748b", "#92400e"};
};
struct Drawing;
struct Snapshot {
    Diagnostic diagnostic;
    std::vector<Node> nodes;
    std::vector<Container> containers;
    std::vector<Edge> edges;
    std::shared_ptr<const Drawing> drawing;
    std::string geometry;
    /** Encode the frozen drawing on request. Layout and inspection never emit SVG. */
    std::string svg() const;
    std::shared_ptr<const LayoutInput> input;
    std::string algorithm;
    std::string profile;
    int capabilities = 0;
    // Composition uses the same margins, routes and colours as the owned result.
    Point minimum, maximum;
    Theme theme;
    ConnectorStyle style = ConnectorStyle::Square;
    std::string spacing;
};
/** Place two completed, flat graph snapshots in a common coordinate system.
 * Shared node positions must agree up to translation. Neither input is mutated.
 * Returned IDs use before. and after. prefixes, including edge endpoints. */
std::shared_ptr<const Snapshot> compare_graphs(const Snapshot &before, const Snapshot &after,
    std::string title, std::string first, std::string second, std::string note);
struct Document {
    Document();
    bool closed = false;
    bool has_positions = false;
    std::shared_ptr<const Identity> identity;
    std::int64_t revision = 0;
    std::vector<Node> nodes;
    std::vector<Container> containers;
    std::vector<Edge> edges;
    Diagnostic diagnostic;
    std::shared_ptr<const Snapshot> last_result;
    void add_node(std::string id, std::string label, double width, double height);
    /** Replace selected spaces with line breaks. The node label remains authoritative. */
    void set_label_lines(const std::string &id, std::string lines);
    void set_node_drawing(const std::string &id, std::string shape, std::string_view outline,
        std::string_view detail, std::string fill, std::string stroke);
    void add_node_text(const std::string &owner, NodeText run);
    void add_node_mark(const std::string &owner, NodeMark mark, std::string_view outline);
    void add_container(std::string id, std::string label, double padding);
    void set_container_extent(const std::string &id, Point origin, double width, double height);
    void add_port(const std::string &owner, std::string name, std::string_view side, double fraction);
    void set_parent(const std::string &child, const std::string &parent);
    void add_edge(std::string id, std::string source, std::string source_port,
                  std::string target, std::string target_port);
    void add_reporting_edge(std::string id, std::string report, std::string manager);
    void add_trunk(std::string id, const std::vector<std::string> &members);
    void rebind_edge(const std::string &id, std::string source_port, std::string target_port);
    void set_edge_head(const std::string &id, std::string_view head);
    void set_edge_label(const std::string &id, std::string label);
    // Reject unknown edges or styles before advancing the document revision.
    void set_edge_style(const std::string &id, std::string_view style);
    void set_edge_clearance(const std::string &id, double points);
    void add_span(std::string id, const std::string &source, Point source_offset,
        const std::string &target, Point target_offset, std::string label,
        std::string_view line, std::string_view head);
    void add_loop_span(std::string id, const std::string &owner, Point source_offset, Point target_offset,
        double reach, std::string label, std::string_view line, std::string_view head);
    void set_span_style(const std::string &id, std::string_view style, std::string_view axis);
    void set_span_caption_offset(const std::string &id, Point offset);
    void set_span_stroke_width(const std::string &id, double width);
    void add_anchored_box(std::string id, const std::string &owner, Point offset, double width,
        double height, std::string fill, std::string stroke);
    void close();
    void move(const std::string &id, Point delta);
    void pin(const std::string &id, Point anchor);
    void unpin(const std::string &id);
    void pin_axis(const std::string &id, std::string_view axis, double anchor);
    void unpin_axis(const std::string &id, std::string_view axis);
    void add_above(std::string id, std::string upper, std::string lower, double gap);
    void add_alignment(std::string id, std::string_view axis, const std::string &first, const std::string &second);
    void add_separation(std::string id, std::string_view axis, const std::string &first,
        const std::string &second, double gap);
    void add_edge_length(std::string id, const std::string &edge, double length, double weight);
    void set_movement_weight(const std::string &id, double weight);
    void prefer_axis(const std::string &id, std::string_view axis, double target, double weight);
    void remove_constraint(const std::string &id);
    void set_connector_style(std::string_view style);
    ConnectorStyle connector_style() const noexcept { return connector_style_; }
    void set_connector_spacing(std::string_view mode);
    void set_theme(Theme value);
    void set_edge_palette(std::array<std::string, 3> colours);
    void set_typeface(std::string_view family);
    const Theme &theme() const noexcept { return theme_; }
    /** Centred label reservation in world points for the current graph style. */
    double label_width(const std::string &label) const;
    /** Height of measured lines including leading and any overhangs, in points. */
    double label_height(const std::string &lines) const;
    /** Supported font names and host availability as JSON, without changing the theme. */
    std::string fonts() const;
    /** Sample a validated native SVG at its PNG delivery size without changing
     * the document. JSON carries mark areas, bounds and contrast, or an
     * explicit reason when the renderer, scene or sampling budget precludes it. */
    std::string sample_ink(const std::string &svg) const;
    ConnectorSpacing connector_spacing() const noexcept { return connector_spacing_; }
    std::shared_ptr<const LayoutInput> capture(Settings settings) const;
    void commit_edit(Document &candidate) noexcept;
    void commit_result(std::shared_ptr<const Snapshot> result) noexcept;

private:
    Theme theme_;
    ConnectorStyle connector_style_ = ConnectorStyle::Square;
    ConnectorSpacing connector_spacing_ = ConnectorSpacing::Compact;
    std::vector<Span> spans_;
    std::vector<AnchoredBox> anchored_boxes_;
    std::vector<AboveConstraint> constraints_;
    std::vector<AxisRelation> axis_relations_;
    std::vector<EdgeLength> edge_lengths_;
    std::vector<AxisPreference> axis_preferences_;
    void add_edge(std::string id, std::string source, std::string source_port,
        std::string target, std::string target_port, bool reporting);
    void add_span(std::string id, const std::string &source, Point source_offset, const std::string &target,
        Point target_offset, std::string label, std::string_view line, std::string_view head,
        std::optional<double> loop_reach);
    void check_constraint_id(const std::string &id, const char *operation) const;
    void add_axis_relation(std::string id, std::string_view axis, const std::string &first,
        const std::string &second, std::optional<double> gap, const char *operation);
};

/** Validate complete UTF-8/XML text; labels additionally reject CR/LF. */
bool valid_text(const std::string &text, std::size_t limit, bool single_line);
/** Check a parent chain in the validated container forest. */
bool is_ancestor(const std::vector<Container> &containers, std::size_t ancestor,
    std::optional<std::size_t> parent);
std::shared_ptr<const Snapshot> layout(const Document &document);
std::shared_ptr<const Snapshot> layout_view(const Document &document, const std::string &engine, Settings settings);
std::shared_ptr<const Snapshot> failed_result(Diagnostic diagnostic);
std::shared_ptr<Positions> position(std::shared_ptr<const LayoutInput> input, const std::string &algorithm);
void validate_preference(const Preference &preference);
std::shared_ptr<Positions> preferred_position(std::shared_ptr<const LayoutInput> input,
    const Preference &preference);
std::shared_ptr<const Snapshot> finish(const Document &document,
    std::shared_ptr<const LayoutInput> input, const Positions &positions);
std::shared_ptr<const Snapshot> reroute(const Document &document);
std::shared_ptr<const Snapshot> refine(const Document &document);
std::string document_id(const LayoutInput &input);
} // namespace diagram
