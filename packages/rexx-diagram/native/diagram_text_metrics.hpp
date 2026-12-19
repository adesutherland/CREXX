/* cREXX License (MIT). Values in unhinted logical drawing points. */
#pragma once
#include <string>
#include <vector>

namespace diagram {
struct Theme;
struct TextStyle {
    std::string family;
    double size;
    int weight;
};
struct TextRect { double x, y, width, height; };
struct TextMetrics {
    TextRect logical, ink;
    double baseline;
    int missing;
    std::vector<std::string> faces;
    // Centring on the advance must leave room for both overhangs.
    double centred_width() const;
    double centred_height() const;
};
struct LabelLine {
    std::string text;
    double offset_y;
    TextMetrics metrics;
};
struct LabelBlock {
    TextMetrics metrics;
    std::vector<LabelLine> lines;
};
// The caller supplies the breaks. Keep logical line centres and bearings
// together so that the SVG encoder never has to perform layout.
LabelBlock measure_block(const TextStyle &style, const std::string &text);
TextStyle label_style(const Theme &theme);
TextStyle caption_style(const Theme &theme);
TextMetrics measure_text(const TextStyle &style, const std::string &text);
const char *text_engine_version();
// Sample native export layers on a common pixel grid. An unsupported target
// returns an explicit reason. The calling Rexx policy owns readability limits.
std::string sample_publication(const std::string &svg);
std::string json(const std::string &text);
}
