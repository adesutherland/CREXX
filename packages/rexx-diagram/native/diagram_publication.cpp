/* cREXX License (MIT). Pixel samples for the native PNG export only. */
#include "diagram_text_metrics.hpp"
#ifdef DIAGRAM_HAS_RSVG
#include <librsvg/rsvg.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <sstream>
#include <stdexcept>

namespace diagram {
namespace {
using Image = std::unique_ptr<RsvgHandle, decltype(&g_object_unref)>;
using Surface = std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)>;
struct Unsupported {};
Image load(const std::string &svg) {
    // No base URI. Only the exporter's closed, local-reference SVG dialect
    // is eligible. This is in-memory sampling with no viewer or file lookup.
    Image handle(rsvg_handle_new_from_data(reinterpret_cast<const guint8 *>(svg.data()), svg.size(), nullptr),
                 g_object_unref);
    if (!handle) throw Unsupported{};
    return handle;
}
std::string attribute(const std::string &tag, const std::string &name) {
    auto start = tag.find(" " + name + "=\"");
    if (start == std::string::npos) return {};
    start += name.size() + 3;
    auto end = tag.find('"', start);
    if (end == std::string::npos) throw Unsupported{};
    return tag.substr(start, end - start);
}
void replace_all(std::string &s, const std::string &from, const std::string &to) {
    for (auto i = s.find(from); i != std::string::npos; i = s.find(from, i + to.size()))
        s.replace(i, from.size(), to);
}
std::string decoded(std::string s) {
    replace_all(s, "&lt;", "<"); replace_all(s, "&gt;", ">");
    replace_all(s, "&quot;", "\""); replace_all(s, "&apos;", "'");
    replace_all(s, "&#9;", "\t"); replace_all(s, "&#10;", "\n");
    replace_all(s, "&#13;", "\r"); replace_all(s, "&amp;", "&");
    return s;
}
struct Context {
    std::string owner, part, family;
};
struct Target {
    Context context;
    std::string id, marker, content;
    double size;
    int weight;
    std::size_t site;
    bool shaft;
};
// Preserve all original transforms, paint order and ancestor clips. The
// serializer uses one flat text element per line and one path per arrow.
std::vector<Target> index_layers(std::string &svg) {
    std::vector<Target> targets;
    std::vector<Context> parents(1);
    for (std::size_t i = 0; (i = svg.find('<', i)) != std::string::npos;) {
        const auto end = svg.find('>', i);
        if (end == std::string::npos || parents.size() > 64) throw Unsupported{};
        auto tag = svg.substr(i, end - i + 1);
        if (tag.find("href=") != std::string::npos || tag.find(" style=") != std::string::npos ||
            tag.find(" id=\"sample-") != std::string::npos) throw Unsupported{};
        if (tag[1] == '/') {
            if (parents.size() == 1) throw Unsupported{};
            parents.pop_back();
            i = end + 1;
            continue;
        }
        Context ctx = parents.back();
        for (auto key : {"data-id", "data-edge-label", "data-span-id", "data-part"}) {
            if (auto value = attribute(tag, key); !value.empty()) ctx.owner = decoded(value);
        }
        if (auto part = attribute(tag, "data-text-id"); !part.empty()) ctx.part = decoded(part);
        if (auto font = attribute(tag, "font-family"); !font.empty()) ctx.family = decoded(font);
        if (svg[end - 1] != '/') parents.push_back(ctx);
        const auto marker = attribute(tag, "marker-end");
        const bool text = tag.rfind("<text ", 0) == 0;
        const bool shaft = tag.rfind("<path ", 0) == 0 && (!marker.empty() ||
            !attribute(tag, "data-id").empty() || !attribute(tag, "stroke-width").empty()) &&
            !ctx.owner.empty() && attribute(tag, "fill") == "none";
        if (!text && marker.empty() && !shaft) { i = end + 1; continue; }
        if (targets.size() >= 256) throw Unsupported{};
        auto id = attribute(tag, "id");
        std::string extra;
        if (id.empty()) {
            id = "sample-ink-" + std::to_string(targets.size());
            extra = " id=\"" + id + "\"";
        }
        const auto site = i + tag.find(' ');
        if (site < i || site > end) throw Unsupported{};
        std::string content;
        double size = 0;
        if (text) {
            auto finish = svg.find('<', end + 1);
            if (finish == std::string::npos || finish - end > 32769) throw Unsupported{};
            content = decoded(svg.substr(end + 1, finish - end - 1));
            // Start/end symbols have no label. Empty placeholders do not
            // require a glyph measurement and must not reduce coverage.
            if (content.empty()) { i = end + 1; continue; }
            size = g_ascii_strtod(attribute(tag, "font-size").c_str(), nullptr);
            if (!(size > 0 && size <= 1024)) throw Unsupported{};
        }
        const int weight = attribute(tag, "font-weight") == "600" ? 600 : 400;
        if (text || !marker.empty()) targets.push_back({ctx, id, marker, content, size, weight, site, false});
        if (shaft) targets.push_back({ctx, id, {}, {}, 0, 0, site, true});
        svg.insert(site, extra);
        i = end + 1 + extra.size();
    }
    if (parents.size() != 1) throw Unsupported{};
    return targets;
}
struct Rect { int x, y, width, height; };
struct Raster {
    Rect bounds;
    Surface surface;
    Raster(RsvgHandle *image, RsvgRectangle viewport, Rect rect, const std::string &id = {})
        : bounds(rect), surface(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, rect.width, rect.height), cairo_surface_destroy) {
        std::unique_ptr<cairo_t, decltype(&cairo_destroy)> cr(cairo_create(surface.get()), cairo_destroy);
        cairo_translate(cr.get(), -rect.x, -rect.y);
        auto ok = id.empty() ? rsvg_handle_render_document(image, cr.get(), &viewport, nullptr) :
                              rsvg_handle_render_layer(image, cr.get(), ("#" + id).c_str(), &viewport, nullptr);
        if (!ok || cairo_status(cr.get()) != CAIRO_STATUS_SUCCESS) throw Unsupported{};
        cairo_surface_flush(surface.get());
    }
    uint32_t at(int x, int y) const {
        auto row = cairo_image_surface_get_data(surface.get()) + (y - bounds.y) * cairo_image_surface_get_stride(surface.get());
        return reinterpret_cast<const uint32_t *>(row)[x - bounds.x];
    }
};
int channel(uint32_t pixel, int shift) {
    // Match the documented white page for transparent pixels.
    return int((pixel >> shift) & 255) + 255 - int(pixel >> 24);
}
double luminance(uint32_t pixel) {
    auto linear = [&](int shift) {
        double v = channel(pixel, shift) / 255.0;
        return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    return .2126 * linear(16) + .7152 * linear(8) + .0722 * linear(0);
}
// Change the target alone. For an arrow clone the referenced marker so a
// second relationship using the same definition cannot affect the probe.
Image variant(std::string svg, const Target &target, const std::string &paint) {
    if (target.shaft) {
        svg.insert(target.site, " style=\"stroke:" + paint + "\"");
    } else if (target.marker.empty()) {
        svg.insert(target.site, " style=\"fill:" + paint + "\"");
    } else if (paint == "none") {
        svg.insert(target.site, " style=\"marker-end:none\"");
    } else {
        const auto &ref = target.marker;
        if (ref.size() < 7 || ref.rfind("url(#", 0) != 0) throw Unsupported{};
        const auto key = ref.substr(5, ref.size() - 6);
        const auto start = svg.find("<marker id=\"" + key + "\"");
        const auto end = svg.find("</marker>", start);
        if (end == std::string::npos || end >= target.site) throw Unsupported{};
        auto marker = svg.substr(start, end + 9 - start);
        marker.replace(12, key.size(), "sample-head");
        const auto path = marker.find("<path ");
        if (path == std::string::npos) throw Unsupported{};
        marker.insert(path + 5, " style=\"" + std::string(attribute(marker, "fill") == "none" ? "stroke:" : "fill:") + paint + "\"");
        svg.insert(target.site, " style=\"marker-end:url(#sample-head)\"");
        svg.insert(start, marker);
    }
    return load(svg);
}
std::string measure(const std::string &svg, const Target &target, RsvgRectangle viewport,
                    RsvgHandle *uncut, RsvgHandle *clipped, const Raster &page, uint64_t &pixels) {
    const auto &ctx = target.context;
    const bool text = target.marker.empty() && !target.shaft;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "{\"id\":" << json(ctx.owner) << ",\"part\":" << json(ctx.part)
        << ",\"kind\":\"" << (text ? "text" : target.shaft ? "stroke" : "arrow") << '"';
    if (text) {
        const auto m = measure_text({ctx.family, target.size, target.weight}, target.content);
        out << ",\"text\":" << json(target.content) << ",\"family\":" << json(ctx.family)
            << ",\"weight\":" << target.weight << ",\"advance_pt\":" << m.logical.width
            << ",\"missing\":" << m.missing << ",\"faces\":[";
        for (std::size_t i = 0; i < m.faces.size(); ++i) out << (i ? "," : "") << json(m.faces[i]);
        out << ']';
    }
    RsvgRectangle ink{}, logical{};
    if (!rsvg_handle_get_geometry_for_layer(uncut, ("#" + target.id).c_str(), &viewport, &ink, &logical, nullptr))
        throw Unsupported{};
    // Include the marker outside its shaft. Round outwards to whole pixels
    // before translating all three views, including outside the page.
    RsvgRectangle world{};
    gboolean has_viewport = false;
    rsvg_handle_get_intrinsic_dimensions(uncut, nullptr, nullptr, nullptr, nullptr, &has_viewport, &world);
    if (!has_viewport || world.width <= 0) throw Unsupported{};
    const double pad = text || target.shaft ? 4 : 4 + 12 * viewport.width / world.width;
    const double l = std::floor(ink.x - pad), t = std::floor(ink.y - pad);
    const double w = std::ceil(ink.x + ink.width + pad) - l, h = std::ceil(ink.y + ink.height + pad) - t;
    if (!(std::abs(l) < 1e6 && std::abs(t) < 1e6 && w > 0 && h > 0 && w <= 16384 && h <= 16384 &&
          w*h <= 4194304 && w*h <= pixels))
        return out.str() + ",\"reason\":\"sample-limit\"}";
    pixels -= static_cast<uint64_t>(w*h);
    const Rect rect{int(l), int(t), int(w), int(h)};
    Raster isolated(uncut, viewport, rect, target.id), cut(clipped, viewport, rect, target.id);
    Raster black(variant(svg, target, "#000000").get(), viewport, rect);
    Raster white(variant(svg, target, "#ffffff").get(), viewport, rect);
    Raster background(variant(svg, target, target.shaft ? "transparent" : "none").get(), viewport, rect);
    int left = rect.x + rect.width, top = rect.y + rect.height, right = rect.x, bottom = rect.y;
    double total = 0, inside = 0, visible = 0;
    std::vector<float> contrast;
    for (int y = rect.y; y < rect.y + rect.height; ++y) {
        for (int x = rect.x; x < rect.x + rect.width; ++x) {
            const int alpha = int(isolated.at(x, y) >> 24);
            if (!alpha) continue;
            total += alpha;
            left = std::min(left, x); right = std::max(right, x + 1);
            top = std::min(top, y); bottom = std::max(bottom, y + 1);
            if (x < 0 || y < 0 || x >= page.bounds.width || y >= page.bounds.height) continue;
            const int clipped_alpha = int(cut.at(x, y) >> 24);
            inside += clipped_alpha;
            const auto exposure = std::clamp(channel(white.at(x, y), 8) - channel(black.at(x, y), 8), 0, clipped_alpha);
            visible += exposure;
            if (exposure < 128) continue;
            double a = luminance(page.at(x, y)), b = luminance(background.at(x, y));
            contrast.push_back(float((std::max(a, b) + .05) / (std::min(a, b) + .05)));
        }
    }
    if (!total) return out.str() + ",\"reason\":\"no-ink\"}";
    out << ",\"bounds_px\":[" << left << ',' << top << ',' << right-left << ',' << bottom-top << ']'
        << ",\"isolated_px\":" << total / 255 << ",\"clipped_px\":" << inside / 255
        << ",\"visible_px\":" << visible / 255 << ",\"contrast\":";
    if (contrast.empty()) out << "null";
    else {
        const auto p = contrast.begin() + (contrast.size() * 9 / 10);
        std::nth_element(contrast.begin(), p, contrast.end());
        out << *p;
    }
    return out.str() + "}";
}
} // namespace
std::string sample_publication(const std::string &source) {
    try {
        if (source.empty() || source.size() > 2097152 || source.find("<!") != std::string::npos ||
            source.find("<?") != std::string::npos)
            throw Unsupported{};
        auto svg = source;
        const auto targets = index_layers(svg);
        if (svg.size() * targets.size() > 33554432) throw Unsupported{};
        const auto source_with_ids = svg;
        auto original = load(svg);
        double width, height;
        if (!rsvg_handle_get_intrinsic_size_in_pixels(original.get(), &width, &height) ||
            !(width >= 1 && width <= 16384 && height > 0 && height <= 16384 && width * height <= 4194304)) throw Unsupported{};
        RsvgRectangle viewport{0, 0, width, height};
        Raster page(original.get(), viewport, {0, 0, int(std::ceil(width)), int(std::ceil(height))});
        auto lines = svg;
        replace_all(lines, " marker-end=", " data-marker-end=");
        auto shafts = load(lines);
        // Isolate glyph fill from the caption halo and arrowheads from shafts.
        for (auto it = targets.rbegin(); it != targets.rend(); ++it)
            if (!it->shaft)
                svg.insert(it->site, it->marker.empty() ? " style=\"stroke:none\"" : " style=\"stroke:transparent\"");
        auto cut = load(svg);
        replace_all(svg, " clip-path=", " data-unused-clip=");
        replace_all(svg, " overflow=\"hidden\"", " overflow=\"visible\"");
        auto uncut = load(svg);
        std::string result = R"({"renderer":"librsvg","backdrop":"white","marks":[)";
        uint64_t pixels = 16777216;
        for (const auto &target : targets) {
            if (result.back() != '[') result += ',';
            auto *base = target.shaft ? shafts.get() : uncut.get();
            result += measure(source_with_ids, target, viewport, base, target.shaft ? base : cut.get(), page, pixels);
        }
        return result + "]}";
    } catch (const Unsupported &) {
        return R"({"reason":"unsupported-scene-or-sample-limit","marks":[]})";
    }
}
}
#else
namespace diagram {
std::string sample_publication(const std::string &) { return R"({"reason":"librsvg-unavailable","marks":[]})"; }
}
#endif
