// =============================================================================
// OBSIDIAN - World view interface
// -----------------------------------------------------------------------------
// The single read-only-ish abstraction that gameplay physics, meshing, lighting
// and interaction use to query the loaded world. Implemented by ChunkManager so
// callers never reach into chunk internals or duplicate coordinate math.
// =============================================================================
#pragma once

#include "world/blocks/block_def.h"
#include <cstdint>

namespace obsidian::world {

class IWorldView {
public:
    virtual ~IWorldView() = default;

    // Runtime block-state id at world coordinates (0 == air when absent).
    virtual uint32_t block(int wx, int wy, int wz) const = 0;

    // Convenience: the BlockDef for a world coordinate (may be air).
    virtual const BlockDef* block_def(int wx, int wy, int wz) const = 0;

    // Is there a collision (solid, non-liquid) block at this coordinate?
    virtual bool is_solid(int wx, int wy, int wz) const = 0;

    // Is the block see-through (air or translucent)?
    virtual bool is_transparent(int wx, int wy, int wz) const = 0;

    virtual uint8_t sky_light(int wx, int wy, int wz) const = 0;
    virtual uint8_t block_light(int wx, int wy, int wz) const = 0;
    virtual uint32_t biome(int wx, int wy, int wz) const = 0;

    // Waterlogging comes from the secondary storage layer (not a block id).
    virtual bool waterlogged(int, int, int) const { return false; }
};

} // namespace obsidian::world
