/* cREXX License (MIT). Drawn paths built from validated orthogonal routes. */
#pragma once

#include "diagram_engine.hpp"

namespace diagram {
std::vector<PathCommand> connector_path(const std::vector<Node> &nodes, const Edge &edge,
                                        ConnectorStyle style);
} // namespace diagram
