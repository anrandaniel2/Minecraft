// =============================================================================
// OBSIDIAN - Axis-aligned bounding box (collision + culling)
// =============================================================================
#pragma once

#include "engine/core/math/vec.h"
#include <algorithm>
#include <ostream>

namespace obsidian::math {

struct AABB {
    vec3 min{0,0,0};
    vec3 max{0,0,0};

    AABB() = default;
    AABB(const vec3& mn, const vec3& mx) : min(mn), max(mx) {}

    static AABB from_center_extent(const vec3& center, const vec3& half) {
        return {center - half, center + half};
    }

    vec3 center() const { return (min + max) * 0.5f; }
    vec3 extent() const { return (max - min) * 0.5f; }

    bool intersects(const AABB& o) const {
        return min.x <= o.max.x && max.x >= o.min.x &&
               min.y <= o.max.y && max.y >= o.min.y &&
               min.z <= o.max.z && max.z >= o.min.z;
    }

    bool contains(const vec3& p) const {
        return p.x >= min.x && p.x <= max.x &&
               p.y >= min.y && p.y <= max.y &&
               p.z >= min.z && p.z <= max.z;
    }

    // Translate and return a new box.
    AABB translated(const vec3& d) const { return {min + d, max + d}; }

    // Expand the box by a per-axis margin (used for swept-collision padding).
    AABB expanded(const vec3& by) const {
        return {min - by, max + by};
    }

    // Intersection volume > 0 (touching faces do not count as overlap).
    bool overlaps_exclusive(const AABB& o) const {
        return min.x < o.max.x && max.x > o.min.x &&
               min.y < o.max.y && max.y > o.min.y &&
               min.z < o.max.z && max.z > o.min.z;
    }
};

inline std::ostream& operator<<(std::ostream& os, const AABB& b) {
    return os << "AABB[" << b.min << ".." << b.max << "]";
}

} // namespace obsidian::math
