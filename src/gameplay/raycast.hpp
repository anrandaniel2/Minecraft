#pragma once
// Voxel raycast (Amanatides & Woo DDA) for block targeting.
#include <optional>

#include "../engine/core/math.hpp"
#include "collision.hpp"

namespace obsidian {

struct RaycastHit {
    IVec3 block{};
    IVec3 face_normal{}; // neighbouring cell offset direction
    Vec3 point{};
    double distance = 0.0;
    uint32_t block_id = 0;
};

// Marches from `origin` along unit-ish `direction` up to max_distance,
// returning the first selectable (has a collision box or cross shape and
// def.selectable) block. Liquids are skipped unless include_liquids.
std::optional<RaycastHit> raycast_blocks(const CollisionWorld& world, const Vec3& origin,
                                         const Vec3& direction, double max_distance,
                                         bool include_liquids = false);

} // namespace obsidian
