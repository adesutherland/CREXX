/* cREXX License (MIT). Constrained refinement of resolved node positions. */
#pragma once

#include "diagram_engine.hpp"

namespace diagram {
inline double axis_extent(const Node &node, Axis axis) { return axis == Axis::X ? node.width : node.height; }
bool uses_general_refinement(const LayoutInput &input);
void solve_refinement(const LayoutInput &input, std::vector<Point> &points, const char *operation,
    const Preference *preference = nullptr, std::size_t preferred_node = 0);
} // namespace diagram
