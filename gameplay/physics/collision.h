// =============================================================================
// OBSIDIAN - Collision detection & resolution
// -----------------------------------------------------------------------------
// Axis-separated swept AABB movement against the block world (the same
// move-Y-then-X-then-Z clip order Minecraft uses), plus block collision shape
// lookup. Collision shapes are full cubes for solid blocks; partial shapes
// (slabs, fences) attach here later without changing the sweep algorithm.
// =============================================================================
#pragma once

#include "world/streaming/world_view.h"
#include "engine/core/math/aabb.h"
#include <vector>

namespace obsidian::gameplay {

// Result of one swept move.
struct MoveResult {
    obsidian::math::AABB finalBox{};   // the body box after clipping
    bool hitX = false, hitY = false, hitZ = false;
    bool onGround = false; // hitY while moving down
};

// Collect world-space AABBs of blocks overlapping `box` (full-cube shapes).
std::vector<obsidian::math::AABB> collect_block_collisions(
    const obsidian::world::IWorldView& view, const obsidian::math::AABB& box);

// Move `body` (a world-space AABB) by `delta`, clipping against the world.
// Axis order Y, X, Z (Bedrock/Java movement order) so landing on ground works
// while sliding along walls.
MoveResult move_aabb(const obsidian::world::IWorldView& view,
                     const obsidian::math::AABB& body,
                     obsidian::math::vec3 delta);

// Does `box` intersect any solid block? (spawn validity checks)
bool box_collides(const obsidian::world::IWorldView& view,
                  const obsidian::math::AABB& box);

} // namespace obsidian::gameplay
