/* cREXX License (MIT). Values in unhinted logical drawing points. */
#pragma once
#include <string>
#include <vector>

namespace diagram {
struct Theme;
struct TextStyle {
    std::string family;
    int size, weight;
};
struct TextRect { double x, y, width, height; };
struct TextMetrics {
    TextRect logical, ink;
    double baseline;
    int missing;
    std::vector<std::string> faces;
    // Centring on the advance must leave room for both overhangs.
    double centred_width() const;
};
TextStyle label_style(const Theme &theme);
TextStyle caption_style(const Theme &theme);
TextMetrics measure_text(const TextStyle &style, const std::string &text);
const char *text_engine_version();
}
