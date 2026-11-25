/* cREXX License (MIT). Native diagram model and owned snapshots. */
#pragma once

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace diagram {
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
struct Node {
    std::string id, label;
    double width = 0, height = 0;
    Point position;
};
struct Edge {
    std::string id, source_port, target_port;
    std::size_t source = 0, target = 0;
    std::vector<Point> points;
};
struct Snapshot {
    Diagnostic diagnostic;
    std::vector<Node> nodes;
    std::vector<Edge> edges;
    std::string svg, geometry;
};
struct Document {
    bool closed = false;
    std::vector<Node> nodes;
    std::vector<Edge> edges;
    Diagnostic diagnostic;
    std::shared_ptr<const Snapshot> last_result;
    void add_node(std::string id, std::string label, double width, double height);
    void add_edge(std::string id, std::string source, std::string source_port,
                  std::string target, std::string target_port);
    void close();
};

/** Validate complete UTF-8/XML text; labels additionally reject CR/LF. */
bool valid_text(const std::string &text, std::size_t limit, bool single_line);
std::shared_ptr<const Snapshot> layout(const Document &document);
std::shared_ptr<const Snapshot> failed_result(Diagnostic diagnostic);
} // namespace diagram
