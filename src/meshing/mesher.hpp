#pragma once
// Terrain section mesher: converts one 16x16x16 section into indexed
// triangle buffers split by material stream (opaque, translucent,
// liquid). Faces are culled against neighbouring blocks sampled through
// the WorldSampler, so section edges are closed correctly. Partial
// blocks emit per-box faces; cross plants emit diagonal quads; liquids
// get a lowered top surface. Biome tints and per-face directional
// shading are baked into vertex colour, light nibbles into the vertex.
//
// This is the correct visible-face algorithm. Greedy rectangle merging
// and template/custom-geometry tessellation are tracked improvements
// in docs/ROADMAP.md (the output vertex format already supports them).
#include <cstdint>
#include <vector>

#include "../engine/core/math.hpp"
#include "../graphics/vertex.hpp"
#include "../world/biome.hpp"
#include "../world/block_def.hpp"
#include "../world/sampler.hpp"

namespace obsidian {

struct MeshStream {
    std::vector<TerrainVertex> vertices;
    std::vector<uint32_t> indices;
    size_t quad_count() const { return indices.size() / 6; }
    bool empty() const { return indices.empty(); }
    void clear() { vertices.clear(); indices.clear(); }
};

struct MeshOutput {
    MeshStream opaque;
    MeshStream translucent;
    MeshStream liquid;
    uint32_t solid_blocks = 0;
    uint32_t sampled_blocks = 0;
    // World-space AABB of emitted geometry (empty when no quads).
    Aabb bounds{};
    bool has_bounds = false;
    size_t total_quads() const {
        return opaque.quad_count() + translucent.quad_count() + liquid.quad_count();
    }
    bool empty() const { return total_quads() == 0; }
};

struct MeshOptions {
    // Emit liquid side faces against air (visible waterfalls).
    bool liquid_side_faces = true;
};

class Mesher {
public:
    explicit Mesher(const BlockRegistry& registry, const BiomeTintTable* tints = nullptr)
        : registry_(registry), tints_(tints) {}

    // Meshes the section whose block origin is `section_origin`
    // (multiples of 16).
    MeshOutput mesh_section(const WorldSampler& world, IVec3 section_origin,
                            const MeshOptions& options = {}) const;

private:
    const BlockRegistry& registry_;
    const BiomeTintTable* tints_;
};

} // namespace obsidian
