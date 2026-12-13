/* cREXX License (MIT). Headless text shaping. No surface or SVG is required. */
#include "diagram_engine.hpp"
#include "diagram_text_metrics.hpp"
#include <pango/pangocairo.h>
#include <algorithm>
#include <memory>

namespace diagram {
const char *text_engine_version() { return pango_version_string(); }

TextStyle caption_style(const Theme &theme) {
    return {theme.typeface.empty() ? (theme.canvas.empty() ? "sans-serif" : "system-ui,sans-serif")
                                   : theme.typeface, 12, 400};
}
TextStyle label_style(const Theme &theme) {
    auto style = caption_style(theme);
    if (!theme.canvas.empty()) { style.size = 13; style.weight = 500; }
    return style;
}
double TextMetrics::centred_width() const {
    const double centre = logical.x + logical.width / 2;
    return std::max({logical.width, 2 * (centre - ink.x), 2 * (ink.x + ink.width - centre)});
}
TextMetrics measure_text(const TextStyle &style, const std::string &text) {
    // The default map is borrowed and thread-local. No Pango object escapes this call.
    auto *map = pango_cairo_font_map_get_default();
    if (!map) throw Error({-3, "measure_text", "", "Pango font map unavailable"});
    std::unique_ptr<PangoContext, decltype(&g_object_unref)> context(
        pango_font_map_create_context(map), g_object_unref);
    std::unique_ptr<cairo_font_options_t, decltype(&cairo_font_options_destroy)> options(
        cairo_font_options_create(), cairo_font_options_destroy);
    cairo_font_options_set_hint_metrics(options.get(), CAIRO_HINT_METRICS_OFF);
    pango_cairo_context_set_font_options(context.get(), options.get());
    pango_context_set_round_glyph_positions(context.get(), false);
    std::unique_ptr<PangoFontDescription, decltype(&pango_font_description_free)> desc(
        pango_font_description_new(), pango_font_description_free);
    pango_font_description_set_family(desc.get(), style.family.c_str());
    pango_font_description_set_absolute_size(desc.get(), style.size * PANGO_SCALE);
    pango_font_description_set_weight(desc.get(), static_cast<PangoWeight>(style.weight));
    std::unique_ptr<PangoLayout, decltype(&g_object_unref)> layout(
        pango_layout_new(context.get()), g_object_unref);
    pango_layout_set_font_description(layout.get(), desc.get());
    pango_layout_set_single_paragraph_mode(layout.get(), true);
    pango_layout_set_text(layout.get(), text.data(), static_cast<int>(text.size()));
    PangoRectangle ink{}, logical{};
    pango_layout_get_extents(layout.get(), &ink, &logical);
    const auto rect = [](PangoRectangle r) {
        constexpr double unit = 1.0 / PANGO_SCALE;
        return TextRect{r.x * unit, r.y * unit, r.width * unit, r.height * unit};
    };
    TextMetrics result{rect(logical), rect(ink), pango_layout_get_baseline(layout.get()) / double(PANGO_SCALE),
                       pango_layout_get_unknown_glyphs_count(layout.get()), {}};
    std::unique_ptr<PangoLayoutIter, decltype(&pango_layout_iter_free)> it(
        pango_layout_get_iter(layout.get()), pango_layout_iter_free);
    do {
        auto *run = pango_layout_iter_get_run_readonly(it.get());
        if (!run || !run->item->analysis.font) continue;
        desc.reset(pango_font_describe(run->item->analysis.font));
        const char *family = pango_font_description_get_family(desc.get());
        if (family && std::find(result.faces.begin(), result.faces.end(), family) == result.faces.end())
            result.faces.emplace_back(family);
    } while (pango_layout_iter_next_run(it.get()));
    return result;
}
}
