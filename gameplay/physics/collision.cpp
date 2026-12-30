// OBSIDIAN - Collision detection & resolution implementation.
#include "gameplay/physics/collision.h"

#include <algorithm>
#include <cmath>

namespace obsidian::gameplay {

using obsidian::math::AABB;
using obsidian::math::vec3;

std::vector<AABB> collect_block_collisions(const obsidian::world::IWorldView& view,
                                           const AABB& box) {
    std::vector<AABB> out;
    // One-block margin on every side: when a swept boundary lands exactly on
    // an integer, floor() would otherwise miss the block sharing that face.
    int x0 = (int)std::floor(box.min.x) - 1, x1 = (int)std::floor(box.max.x) + 1;
    int y0 = (int)std::floor(box.min.y) - 1, y1 = (int)std::floor(box.max.y) + 1;
    int z0 = (int)std::floor(box.min.z) - 1, z1 = (int)std::floor(box.max.z) + 1;
    for (int x = x0; x <= x1; ++x) {
        for (int y = y0; y <= y1; ++y) {
            for (int z = z0; z <= z1; ++z) {
                if (view.is_solid(x, y, z))
                    out.push_back(AABB{vec3{(float)x, (float)y, (float)z},
                                       vec3{(float)x + 1, (float)y + 1, (float)z + 1}});
            }
        }
    }
    return out;
}

namespace {

constexpr float kEps = 1e-7f;

// Open-interval overlap: exact edge contact does not collide (lets the body
// rest flush against walls and floors without jitter).
inline bool overlaps(float aMin, float aMax, float bMin, float bMax) {
    return aMin < bMax - kEps && aMax > bMin + kEps;
}

// Clip one axis of movement against every block, translating `cur` as we go
// (so later axes see the post-clip position — Minecraft's Y,X,Z order).
void clip_pass(const std::vector<AABB>& blocks, AABB& cur, int axis, float delta,
               bool& hit) {
    if (delta == 0.0f) return;
    for (const auto& b : blocks) {
        // The block constrains this axis only if the body overlaps it on the
        // two other axes (after earlier axis passes).
        bool cross = true;
        float cMin, cMax, bMin, bMax;
        for (int a = 0; a < 3; ++a) {
            if (a == axis) continue;
            cMin = (a == 0 ? cur.min.x : a == 1 ? cur.min.y : cur.min.z);
            cMax = (a == 0 ? cur.max.x : a == 1 ? cur.max.y : cur.max.z);
            bMin = (a == 0 ? b.min.x : a == 1 ? b.min.y : b.min.z);
            bMax = (a == 0 ? b.max.x : a == 1 ? b.max.y : b.max.z);
            if (!overlaps(cMin, cMax, bMin, bMax)) { cross = false; break; }
        }
        if (!cross) continue;

        float* curMin = axis == 0 ? &cur.min.x : axis == 1 ? &cur.min.y : &cur.min.z;
        float* curMax = axis == 0 ? &cur.max.x : axis == 1 ? &cur.max.y : &cur.max.z;
        const float bLo = axis == 0 ? b.min.x : axis == 1 ? b.min.y : b.min.z;
        const float bHi = axis == 0 ? b.max.x : axis == 1 ? b.max.y : b.max.z;

        if (delta > 0.0f && *curMax <= bLo + kEps) {
            float room = bLo - *curMax;
            if (room <= delta) { delta = std::max(room, 0.0f); hit = true; }
        } else if (delta < 0.0f && *curMin >= bHi - kEps) {
            float room = bHi - *curMin;
            if (room >= delta) { delta = std::min(room, 0.0f); hit = true; }
        }
    }
    if (axis == 0) { cur.min.x += delta; cur.max.x += delta; }
    else if (axis == 1) { cur.min.y += delta; cur.max.y += delta; }
    else { cur.min.z += delta; cur.max.z += delta; }
}

} // namespace

MoveResult move_aabb(const obsidian::world::IWorldView& view,
                     const AABB& body, vec3 delta) {
    MoveResult res;
    // Sweep region covers body plus the full intended movement.
    AABB swept = body;
    swept.min = swept.min + vec3{std::min(delta.x, 0.f), std::min(delta.y, 0.f),
                                 std::min(delta.z, 0.f)};
    swept.max = swept.max + vec3{std::max(delta.x, 0.f), std::max(delta.y, 0.f),
                                 std::max(delta.z, 0.f)};
    std::vector<AABB> blocks = collect_block_collisions(view, swept);

    AABB cur = body;
    clip_pass(blocks, cur, 1, delta.y, res.hitY); // ground/ceiling first
    clip_pass(blocks, cur, 0, delta.x, res.hitX); // then slide along walls
    clip_pass(blocks, cur, 2, delta.z, res.hitZ);

    res.finalBox = cur;
    res.onGround = res.hitY && delta.y < 0.0f;
    return res;
}

bool box_collides(const obsidian::world::IWorldView& view, const AABB& box) {
    int x0 = (int)std::floor(box.min.x), x1 = (int)std::floor(box.max.x);
    int y0 = (int)std::floor(box.min.y), y1 = (int)std::floor(box.max.y);
    int z0 = (int)std::floor(box.min.z), z1 = (int)std::floor(box.max.z);
    for (int x = x0; x <= x1; ++x)
        for (int y = y0; y <= y1; ++y)
            for (int z = z0; z <= z1; ++z) {
                if (!view.is_solid(x, y, z)) continue;
                // Open-interval overlap: exact face contact is not collision.
                if (box.min.x < x + 1 - kEps && box.max.x > x + kEps &&
                    box.min.y < y + 1 - kEps && box.max.y > y + kEps &&
                    box.min.z < z + 1 - kEps && box.max.z > z + kEps)
                    return true;
            }
    return false;
}

} // namespace obsidian::gameplay
