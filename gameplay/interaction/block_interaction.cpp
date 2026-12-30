// OBSIDIAN - Block targeting & interaction implementation.
#include "gameplay/interaction/block_interaction.h"
#include "world/meshing/terrain_vertex.h" // FACE_* order
#include "world/meshing/block_geometry.h" // kFaceNormals
#include "world/blocks/block_registry.h"

#include <algorithm>
#include <cmath>
#include <cfloat>

namespace obsidian::gameplay {

using obsidian::math::vec3;
using obsidian::world::BlockDef;

std::optional<BlockHit> raycast_blocks(const obsidian::world::IWorldView& view,
                                       const vec3& origin, const vec3& dir,
                                       float maxDist, bool includeLiquids) {
    auto& reg = obsidian::world::BlockRegistry::instance();
    int x = (int)std::floor(origin.x);
    int y = (int)std::floor(origin.y);
    int z = (int)std::floor(origin.z);

    const int stepX = dir.x > 0 ? 1 : (dir.x < 0 ? -1 : 0);
    const int stepY = dir.y > 0 ? 1 : (dir.y < 0 ? -1 : 0);
    const int stepZ = dir.z > 0 ? 1 : (dir.z < 0 ? -1 : 0);

    const float deltaX = stepX != 0 ? std::abs(1.0f / dir.x) : FLT_MAX;
    const float deltaY = stepY != 0 ? std::abs(1.0f / dir.y) : FLT_MAX;
    const float deltaZ = stepZ != 0 ? std::abs(1.0f / dir.z) : FLT_MAX;

    float tMaxX = stepX != 0
        ? (stepX > 0 ? ((float)(x + 1) - origin.x) : (origin.x - (float)x)) * deltaX
        : FLT_MAX;
    float tMaxY = stepY != 0
        ? (stepY > 0 ? ((float)(y + 1) - origin.y) : (origin.y - (float)y)) * deltaY
        : FLT_MAX;
    float tMaxZ = stepZ != 0
        ? (stepZ > 0 ? ((float)(z + 1) - origin.z) : (origin.z - (float)z)) * deltaZ
        : FLT_MAX;

    int face = -1;
    float t = 0.0f;
    // Check the starting cell first (e.g. inside tall grass).
    {
        const auto* def = reg.byId(view.block(x, y, z));
        if (def && def->renderable && (includeLiquids || !def->liquid)) {
            return BlockHit{x, y, z, -1, vec3{0, 1, 0}, 0.0f};
        }
    }

    while (t <= maxDist) {
        if (tMaxX < tMaxY && tMaxX < tMaxZ) {
            x += stepX; t = tMaxX; tMaxX += deltaX; face = stepX > 0 ? obsidian::world::FACE_WEST : obsidian::world::FACE_EAST;
        } else if (tMaxY < tMaxZ) {
            y += stepY; t = tMaxY; tMaxY += deltaY; face = stepY > 0 ? obsidian::world::FACE_DOWN : obsidian::world::FACE_UP;
        } else {
            z += stepZ; t = tMaxZ; tMaxZ += deltaZ; face = stepZ > 0 ? obsidian::world::FACE_NORTH : obsidian::world::FACE_SOUTH;
        }
        if (t > maxDist) break;

        const auto* def = reg.byId(view.block(x, y, z));
        if (def && def->renderable && (includeLiquids || !def->liquid)) {
            BlockHit hit;
            hit.x = x; hit.y = y; hit.z = z;
            hit.face = face;
            hit.distance = t;
            const float (&n)[3] = obsidian::world::kFaceNormals[face];
            hit.normal = vec3{n[0], n[1], n[2]};
            return hit;
        }
    }
    return std::nullopt;
}

float BlockBreaker::mine(const BlockHit& hit, float dt, bool activelyMining) {
    if (!activelyMining) { reset(); return 0.0f; }
    if (!hasTarget_ || tx_ != hit.x || ty_ != hit.y || tz_ != hit.z) {
        tx_ = hit.x; ty_ = hit.y; tz_ = hit.z;
        hasTarget_ = true;
        progress_ = 0.0f;
    }
    auto& reg = obsidian::world::BlockRegistry::instance();
    const BlockDef* def = reg.byId(view_.block(tx_, ty_, tz_));
    if (!def) return progress_;
    if (def->hardness < 0.0f) return 0.0f; // unbreakable (bedrock, barrier)
    // Vanilla-ish: seconds ~= hardness * 1.5 for hand-breakable blocks.
    float seconds = std::max(def->hardness * 1.5f, 0.05f);
    progress_ += dt / seconds;
    if (progress_ > 1.0f) progress_ = 1.0f;
    return progress_;
}

} // namespace obsidian::gameplay
