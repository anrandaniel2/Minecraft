// =============================================================================
// OBSIDIAN - Section mesher
// -----------------------------------------------------------------------------
// Converts one 16x16x16 section into render geometry using the world view for
// all neighbor queries (so faces at section/chunk boundaries are culled
// correctly against resident neighbors). Produces three render layers
// (opaque / cutout / translucent) with per-face packed light, biome tinting
// and liquid surface shaping.
// =============================================================================
#pragma once

#include "world/meshing/terrain_vertex.h"
#include "world/streaming/world_view.h"
#include "world/biomes/biome.h"
#include <cstdint>

namespace obsidian::world {

struct MeshStats {
    uint32_t quads[(int)MeshLayer::Count] = {0, 0, 0};
    uint32_t total_quads() const {
        return quads[0] + quads[1] + quads[2];
    }
};

class SectionMesher {
public:
    explicit SectionMesher(const IWorldView& view) : view_(view) {}

    // Mesh section `sectionIdx` of chunk (cx, cz). Vertices are section-local
    // (0..16); `mesh` is reset first. Returns quad statistics.
    MeshStats mesh_section(int cx, int cz, int sectionIdx, SectionMesh& mesh);

private:
    // Per-face tint color resolution: biome color x block tint kind.
    void resolve_tint(uint32_t biomeId, TintKind kind, uint8_t& r, uint8_t& g, uint8_t& b) const;

    const IWorldView& view_;
};

} // namespace obsidian::world
