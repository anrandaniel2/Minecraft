#include "renderer/renderer_types.h"

#include <algorithm>
#include <limits>

namespace obsidian {

void Mesh::recalculate_bounds() {
    if (vertices.empty()) {
        has_bounds = false;
        return;
    }
    bounds.minimum = bounds.maximum = vertices.front().position;
    for (const auto& vertex : vertices) {
        bounds.minimum.x = std::min(bounds.minimum.x, vertex.position.x);
        bounds.minimum.y = std::min(bounds.minimum.y, vertex.position.y);
        bounds.minimum.z = std::min(bounds.minimum.z, vertex.position.z);
        bounds.maximum.x = std::max(bounds.maximum.x, vertex.position.x);
        bounds.maximum.y = std::max(bounds.maximum.y, vertex.position.y);
        bounds.maximum.z = std::max(bounds.maximum.z, vertex.position.z);
    }
    has_bounds = true;
}

} // namespace obsidian
