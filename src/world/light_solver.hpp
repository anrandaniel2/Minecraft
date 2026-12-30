#pragma once
// Bounded flood-fill light solver for a chunk region. Seeds are sky
// light entering from above the region and block-light emitters;
// propagation attenuates by each cell's light opacity (minimum loss 1),
// which reproduces the core behaviour: open sky is fully lit, occluded
// interiors fall off with distance, glow blocks radiate. It is a region
// recompute (not incremental dirty propagation); the incremental solver
// is tracked as a roadmap item — the interface is the same.
#include <cstdint>

#include "../engine/core/math.hpp"

namespace obsidian {

class ChunkStore;

struct LightSolveStats {
    uint64_t cells_visited = 0;
    uint64_t cells_changed = 0;
};

// Recomputes sky+block light over the block box [min, max] (inclusive) in
// one dimension and writes results into the store's light sections.
LightSolveStats solve_light_region(ChunkStore& store, int32_t dimension, IVec3 min_block,
                                   IVec3 max_block);

} // namespace obsidian
