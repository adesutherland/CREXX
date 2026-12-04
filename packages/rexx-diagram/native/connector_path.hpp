/* cREXX License (MIT). Drawn paths built from validated orthogonal routes. */
#pragma once

#include "diagram_engine.hpp"

namespace diagram {
std::vector<PathCommand> connector_path(const Snapshot &snapshot, const Edge &edge,
                                        ConnectorStyle style, const std::vector<std::size_t> &blocked_frames);
} // namespace diagram
