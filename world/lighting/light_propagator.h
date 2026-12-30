// =============================================================================
// OBSIDIAN - Voxel lighting propagation (sky + block light)
// -----------------------------------------------------------------------------
// Bounded BFS flood-fill over the loaded world view, honoring per-block light
// opacity and emissive block definitions. Propagates across chunk boundaries
// into resident neighbors so chunk seams are lit consistently.
// =============================================================================
#pragma once

#include "world/streaming/world_view.h"
#include <cstdint>
#include <utility>
#include <vector>

namespace obsidian::world {

// World view extended with light writes (implemented by ChunkManager).
class ILightWorld : public IWorldView {
public:
    virtual void set_sky_light(int wx, int wy, int wz, uint8_t level) = 0;
    virtual void set_block_light(int wx, int wy, int wz, uint8_t level) = 0;
    // Whether the chunk containing (wx,wy,wz) is resident and writable.
    virtual bool has_chunk_at(int wx, int wz) const = 0;
};

class LightPropagator {
public:
    explicit LightPropagator(ILightWorld& world) : world_(world) {}

    // Recompute lighting for one chunk column (and spill into resident neighbors).
    void propagate_column(int chunkX, int chunkZ);

    // Recompute lighting for a rectangle of columns.
    void propagate_region(int cx0, int cz0, int cx1, int cz1);

    static constexpr uint8_t kMaxLight = 15;

private:
    struct Node { int x, y, z; uint8_t level; };
    void propagate_sky(int x0, int z0, int x1, int z1);
    void propagate_blocks(int x0, int z0, int x1, int z1);
    void enqueue(std::vector<Node>& q, size_t& head, int x, int y, int z, uint8_t level);

    ILightWorld& world_;
    static constexpr size_t kMaxQueue = 1u << 18; // bounded for mobile memory
};

} // namespace obsidian::world
