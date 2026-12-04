/* cREXX License (MIT). Native diagram model and owned snapshots. */
#pragma once

#include <memory>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace diagram {
inline constexpr double geometry_epsilon = 1e-6;
inline constexpr double clearance = 8;
inline constexpr char preferred_position_name[] = "preferred-position";
inline constexpr int preferred_position_capabilities = 7;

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
enum class ConnectorStyle { Square, Rounded, Flowing };
struct PathCommand {
    char op;
    Point end, control1, control2;
};
struct Node {
    std::string id, label;
    double width = 0, height = 0;
    Point position;
    bool pinned = false;
    Point anchor;
    std::optional<std::size_t> parent;
};
struct Container {
    std::string id, label;
    double padding;
    std::optional<std::size_t> parent;
    // Bounds are derived from node positions for a fitted snapshot.
    Point position;
    double width = 0, height = 0;
};
struct Edge {
    std::string id, source_port, target_port;
    std::size_t source = 0, target = 0;
    std::vector<Point> points;
};
struct AboveConstraint {
    std::string id;
    std::size_t upper, lower;
    double gap;
};
struct Settings { std::int64_t seed = 1; bool use_previous = false; };
struct Identity { std::uint64_t number; };
struct LayoutInput {
    std::shared_ptr<const Identity> identity;
    std::int64_t revision = 0;
    Settings settings;
    bool has_previous = false, has_cycles = false;
    std::vector<Node> nodes;
    std::vector<Container> containers;
    std::vector<Edge> edges;
    std::vector<AboveConstraint> constraints;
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
struct Snapshot {
    Diagnostic diagnostic;
    std::vector<Node> nodes;
    std::vector<Container> containers;
    std::vector<Edge> edges;
    std::string svg, geometry;
    std::shared_ptr<const LayoutInput> input;
    std::string algorithm;
    std::string profile;
    int capabilities = 0;
};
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
    void add_container(std::string id, std::string label, double padding);
    void set_parent(const std::string &child, const std::string &parent);
    void add_edge(std::string id, std::string source, std::string source_port,
                  std::string target, std::string target_port);
    void close();
    void move(const std::string &id, Point delta);
    void pin(const std::string &id, Point anchor);
    void unpin(const std::string &id);
    void add_above(std::string id, std::string upper, std::string lower, double gap);
    void remove_constraint(const std::string &id);
    void set_connector_style(std::string_view style);
    ConnectorStyle connector_style() const noexcept { return connector_style_; }
    std::shared_ptr<const LayoutInput> capture(Settings settings) const;
    void commit_edit(Document &candidate) noexcept;
    void commit_result(std::shared_ptr<const Snapshot> result) noexcept;

private:
    ConnectorStyle connector_style_ = ConnectorStyle::Square;
    std::vector<AboveConstraint> constraints_;
};

/** Validate complete UTF-8/XML text; labels additionally reject CR/LF. */
bool valid_text(const std::string &text, std::size_t limit, bool single_line);
/** Check a parent chain in the validated container forest. */
bool is_ancestor(const std::vector<Container> &containers, std::size_t ancestor,
    std::optional<std::size_t> parent);
std::shared_ptr<const Snapshot> layout(const Document &document);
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
