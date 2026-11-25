/* cREXX License (MIT). Graphviz placement and libavoid routing adapters. */
#include "diagram_engine.hpp"
#include <cgraph.h>
#include <gvc.h>
#include <libavoid/libavoid.h>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <mutex>
#include <sstream>
#include <utility>

namespace diagram {
namespace {
constexpr double tolerance = 1e-6;
constexpr double clearance = 8;
std::mutex graphviz_mutex;
std::string *graphviz_message = nullptr; // Only accessed under graphviz_mutex.

[[noreturn]] void fail(int code, const std::string &operation,
                       const std::string &id, const std::string &message) {
    throw Error({code, operation, id, message});
}
void require_open(const Document &document, const char *operation) {
    if (document.closed) fail(-2, operation, "", "document is closed");
}
std::size_t node_index(const Document &document, const std::string &id) {
    for (std::size_t i = 0; i < document.nodes.size(); ++i)
        if (document.nodes[i].id == id) return i;
    fail(-1, "add_edge", id, "unknown node ID");
}
bool port_name(const std::string &port) { return port == "west" || port == "east"; }
Point port_position(const Node &node, const std::string &port) {
    return {node.position.x + (port == "east" ? node.width : 0),
            node.position.y + node.height / 2};
}
bool near(double a, double b) { return std::abs(a - b) <= tolerance; }
bool finite(Point p) { return std::isfinite(p.x) && std::isfinite(p.y); }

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
void place(Snapshot &snapshot) {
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
    }
    for (std::size_t i = 0; i < snapshot.edges.size(); ++i) {
        const auto &edge = snapshot.edges[i];
        std::string id = "e" + std::to_string(i);
        if (!agedge(call.graph, nodes[edge.source], nodes[edge.target], id.data(), 1))
            fail(-4, "layout", edge.id, "cannot create layout edge");
    }
    if (gvLayout(call.context, call.graph, "dot") != 0)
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

bool segment_hits(Point a, Point b, const Node &node) {
    const double left = node.position.x - clearance;
    const double right = node.position.x + node.width + clearance;
    const double top = node.position.y - clearance;
    const double bottom = node.position.y + node.height + clearance;
    if (near(a.y, b.y))
        return a.y > top + tolerance && a.y < bottom - tolerance &&
               std::max(a.x, b.x) > left + tolerance && std::min(a.x, b.x) < right - tolerance;
    return a.x > left + tolerance && a.x < right - tolerance &&
           std::max(a.y, b.y) > top + tolerance && std::min(a.y, b.y) < bottom - tolerance;
}
void validate_route(const Snapshot &snapshot, const Edge &edge) {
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
        (edge.source_port == "east" ? source_out <= tolerance : source_out >= -tolerance) ||
        (edge.target_port == "east" ? target_out <= tolerance : target_out >= -tolerance))
        fail(-3, "route", edge.id, "route violates the port direction");
    for (std::size_t i = 0; i < points.size(); ++i) {
        if (!finite(points[i])) fail(-3, "route", edge.id, "non-finite route point");
        if (i == 0) continue;
        if (!near(points[i - 1].x, points[i].x) && !near(points[i - 1].y, points[i].y))
            fail(-3, "route", edge.id, "non-orthogonal route segment");
        for (std::size_t n = 0; n < snapshot.nodes.size(); ++n) {
            if ((n == edge.source && i == 1) || (n == edge.target && i + 1 == points.size())) continue;
            if (segment_hits(points[i - 1], points[i], snapshot.nodes[n]))
                fail(-3, "route", edge.id, "route violates clearance at node " + snapshot.nodes[n].id);
        }
    }
}
void route(Snapshot &snapshot) {
    Avoid::Router router(Avoid::OrthogonalRouting);
    router.setRoutingParameter(Avoid::shapeBufferDistance, clearance);
    std::vector<Avoid::ShapeRef *> shapes;
    for (std::size_t i = 0; i < snapshot.nodes.size(); ++i) {
        const auto &node = snapshot.nodes[i];
        Avoid::Rectangle rectangle(Avoid::Point(node.position.x, node.position.y),
                                   Avoid::Point(node.position.x + node.width, node.position.y + node.height));
        auto *shape = new Avoid::ShapeRef(&router, rectangle, static_cast<unsigned>(i + 1));
        shapes.push_back(shape); // Router owns shapes, pins and connectors.
        auto *west = new Avoid::ShapeConnectionPin(shape, 1, 0, 0.5, true, 0, Avoid::ConnDirLeft);
        west->setExclusive(false);
        auto *east = new Avoid::ShapeConnectionPin(shape, 2, 1, 0.5, true, 0, Avoid::ConnDirRight);
        east->setExclusive(false);
    }
    std::vector<Avoid::ConnRef *> connectors;
    for (std::size_t i = 0; i < snapshot.edges.size(); ++i) {
        const auto &edge = snapshot.edges[i];
        auto *connector = new Avoid::ConnRef(&router, static_cast<unsigned>(129 + i));
        connector->setRoutingType(Avoid::ConnType_Orthogonal);
        connector->setEndpoints(Avoid::ConnEnd(shapes[edge.source], edge.source_port == "west" ? 1 : 2),
                                Avoid::ConnEnd(shapes[edge.target], edge.target_port == "west" ? 1 : 2));
        connectors.push_back(connector);
    }
    router.processTransaction();
    for (std::size_t i = 0; i < connectors.size(); ++i) {
        const auto &polyline = connectors[i]->displayRoute();
        auto &points = snapshot.edges[i].points;
        for (const auto &point : polyline.ps) {
            Point p{point.x, point.y};
            if (points.empty() || !near(points.back().x, p.x) || !near(points.back().y, p.y))
                points.push_back(p);
        }
        validate_route(snapshot, snapshot.edges[i]);
    }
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
void serialize(Snapshot &snapshot) {
    double left = std::numeric_limits<double>::infinity(), top = left;
    double right = -left, bottom = -left;
    auto bounds = [&](Point p) {
        left = std::min(left, p.x); top = std::min(top, p.y);
        right = std::max(right, p.x); bottom = std::max(bottom, p.y);
    };
    for (const auto &node : snapshot.nodes) {
        bounds(node.position);
        bounds({node.position.x + node.width, node.position.y + node.height});
    }
    for (const auto &edge : snapshot.edges) for (Point p : edge.points) bounds(p);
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
    geometry << "{\"version\":1,\"units\":\"pt\",\"orientation\":\"x-right-y-down\",\"bounds\":["
             << left << ',' << top << ',' << right - left << ',' << bottom - top << "],\"nodes\":[";
    for (std::size_t i = 0; i < snapshot.edges.size(); ++i) {
        const auto &edge = snapshot.edges[i];
        svg << "<path id=\"e" << i << "\" data-id=\"" << xml(edge.id)
            << "\" fill=\"none\" stroke=\"#475569\" stroke-width=\"1.5\" marker-end=\"url(#arrow)\" d=\"";
        for (std::size_t p = 0; p < edge.points.size(); ++p)
            svg << (p == 0 ? "M" : " L") << edge.points[p].x << ' ' << edge.points[p].y;
        svg << "\"/>\n";
    }
    for (std::size_t i = 0; i < snapshot.nodes.size(); ++i) {
        const auto &node = snapshot.nodes[i];
        if (i) geometry << ',';
        geometry << "{\"id\":" << json(node.id) << ",\"label\":" << json(node.label)
                 << ",\"x\":" << node.position.x << ",\"y\":" << node.position.y
                 << ",\"width\":" << node.width << ",\"height\":" << node.height << ",\"ports\":{";
        for (int p = 0; p < 2; ++p) {
            const auto name = p == 0 ? "west" : "east";
            const auto point = port_position(node, name);
            if (p) geometry << ',';
            geometry << json(name) << ":[" << point.x << ',' << point.y << ']';
        }
        geometry << "}}";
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
        geometry << "]}";
    }
    geometry << "]}"; svg << "</svg>\n";
    snapshot.geometry = geometry.str(); snapshot.svg = svg.str();
}
} // namespace

Error::Error(Diagnostic value) : std::runtime_error(value.message), diagnostic(std::move(value)) {}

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
    for (const auto &node : nodes) if (node.id == id) fail(-1, "add_node", id, "duplicate node ID");
    nodes.push_back({std::move(id), std::move(label), width, height, {}});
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
    edges.push_back({std::move(id), std::move(source_port), std::move(target_port), source_index, target_index, {}});
}
void Document::close() { closed = true; nodes.clear(); edges.clear(); }
std::shared_ptr<const Snapshot> layout(const Document &document) {
    require_open(document, "layout");
    if (document.nodes.empty()) fail(-1, "layout", "", "document has no nodes");
    auto result = std::make_shared<Snapshot>();
    result->nodes = document.nodes; result->edges = document.edges;
    place(*result); route(*result); serialize(*result);
    result->diagnostic.operation = "layout";
    return result;
}
std::shared_ptr<const Snapshot> failed_result(Diagnostic diagnostic) {
    auto result = std::make_shared<Snapshot>();
    result->diagnostic = std::move(diagnostic);
    return result;
}
} // namespace diagram
