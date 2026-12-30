// =============================================================================
// OBSIDIAN - View frustum (Gribb-Hartmann plane extraction)
// -----------------------------------------------------------------------------
// Extracts the 6 clipping planes from a view-projection matrix and tests AABBs
// (chunk sections) and spheres (entities) for visibility. Renderer-independent
// so the CPU culling pass is testable headless.
// =============================================================================
#pragma once

#include "engine/core/math/mat.h"
#include "engine/core/math/aabb.h"
#include <array>
#include <cmath>

namespace obsidian::math {

class Frustum {
public:
    // Build from a clip-space view-projection matrix (row4 = clip w row).
    static Frustum from_view_proj(const Mat4& vp) {
        Frustum f;
        // Plane extraction for column-major m[col*4+row]. Row i vector:
        // (m[0*4+i], m[1*4+i], m[2*4+i], m[3*4+i]).
        auto row = [&](int i, int c) { return vp.m[c * 4 + i]; };
        auto set = [&](int idx, float a, float b, float c, float d) {
            float len = std::sqrt(a * a + b * b + c * c);
            if (len > 1e-8f) { a /= len; b /= len; c /= len; d /= len; }
            f.planes_[idx] = {a, b, c, d};
        };
        set(0, row(3,0)+row(0,0), row(3,1)+row(0,1), row(3,2)+row(0,2), row(3,3)+row(0,3)); // left
        set(1, row(3,0)-row(0,0), row(3,1)-row(0,1), row(3,2)-row(0,2), row(3,3)-row(0,3)); // right
        set(2, row(3,0)+row(1,0), row(3,1)+row(1,1), row(3,2)+row(1,2), row(3,3)+row(1,3)); // bottom
        set(3, row(3,0)-row(1,0), row(3,1)-row(1,1), row(3,2)-row(1,2), row(3,3)-row(1,3)); // top
        set(4, row(3,0)+row(2,0), row(3,1)+row(2,1), row(3,2)+row(2,2), row(3,3)+row(2,3)); // near
        set(5, row(3,0)-row(2,0), row(3,1)-row(2,1), row(3,2)-row(2,2), row(3,3)-row(2,3)); // far
        return f;
    }

    // Distance from plane to point (positive = inside half-space).
    float plane_distance(int idx, float x, float y, float z) const {
        const auto& p = planes_[idx];
        return p[0] * x + p[1] * y + p[2] * z + p[3];
    }

    // Positive-vertex AABB test: fully outside any plane => culled.
    bool intersects_aabb(const AABB& box) const {
        const float xs[2] = {box.min.x, box.max.x};
        const float ys[2] = {box.min.y, box.max.y};
        const float zs[2] = {box.min.z, box.max.z};
        for (int i = 0; i < 6; ++i) {
            // Choose the AABB corner most likely inside this plane.
            float px = planes_[i][0] >= 0 ? xs[1] : xs[0];
            float py = planes_[i][1] >= 0 ? ys[1] : ys[0];
            float pz = planes_[i][2] >= 0 ? zs[1] : zs[0];
            if (plane_distance(i, px, py, pz) < 0) return false;
        }
        return true;
    }

    bool contains_sphere(float x, float y, float z, float radius) const {
        for (int i = 0; i < 6; ++i)
            if (plane_distance(i, x, y, z) < -radius) return false;
        return true;
    }

private:
    std::array<std::array<float, 4>, 6> planes_{};
};

} // namespace obsidian::math
