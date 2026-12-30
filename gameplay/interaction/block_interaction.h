// =============================================================================
// OBSIDIAN - Block targeting (voxel raycast) & interaction
// -----------------------------------------------------------------------------
// Amanatides-Woo voxel traversal from the camera through the world view,
// returning the hit block and the face normal for placement. Mining progress
// accumulates by block hardness; breaking/placing emit world edits.
// =============================================================================
#pragma once

#include "world/streaming/world_view.h"
#include "engine/core/math/vec.h"
#include <cstdint>
#include <optional>

namespace obsidian::gameplay {

struct BlockHit {
    int x = 0, y = 0, z = 0;          // hit block cell
    int face = -1;                     // FACE_* of the hit face (terrain order)
    obsidian::math::vec3 normal{0, 0, 0};
    float distance = 0.0f;             // ray distance to the hit
};

// Traverse the world from `origin` along `dir` (normalized) up to `maxDist`.
// Liquid blocks are ignored unless `includeLiquids`. Returns nullopt on miss.
std::optional<BlockHit> raycast_blocks(const obsidian::world::IWorldView& view,
                                       const obsidian::math::vec3& origin,
                                       const obsidian::math::vec3& dir,
                                       float maxDist = 5.0f,
                                       bool includeLiquids = false);

// Mining/breaking state machine for the currently targeted block.
class BlockBreaker {
public:
    BlockBreaker(const obsidian::world::IWorldView& view) : view_(view) {}

    // Continue (or begin) mining the block at `hit`. Returns 0..1 progress.
    // Reset automatically when the target changes or mining stops.
    float mine(const BlockHit& hit, float dt, bool activelyMining);

    // True when the current target has fully mined and should break this tick.
    bool ready_to_break() const { return progress_ >= 1.0f; }
    void reset() { hasTarget_ = false; progress_ = 0.0f; }
    float progress() const { return progress_; }

private:
    const obsidian::world::IWorldView& view_;
    bool hasTarget_ = false;
    int tx_ = 0, ty_ = 0, tz_ = 0;
    float progress_ = 0.0f;
};

} // namespace obsidian::gameplay
