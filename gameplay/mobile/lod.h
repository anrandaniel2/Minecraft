// =============================================================================
// OBSIDIAN - Level-of-detail selection (mobile optimization)
// -----------------------------------------------------------------------------
// Distance-based LOD tiers for chunks, entities and particles. Higher
// distances drop progressively more detail: fewer vertices per chunk,
// simplified entity models, particle batching. The controller is
// deterministic and frame-rate independent.
// =============================================================================
#pragma once

#include <cstdint>

namespace obsidian::gameplay::mobile {

enum class LodLevel : uint8_t { Full = 0, Medium = 1, Low = 2, None = 3 };

// Three tiers: near (full detail), mid (skip section subdivisions), far
// (render a single billboard/low-poly proxy instead of the full mesh).
struct LodConfig {
    float fullDistance = 48.0f;    // chunks/entities within this render full
    float mediumDistance = 96.0f;  // within this render medium
    float lowDistance = 192.0f;    // within this render low; beyond -> None
};

class LodSelector {
public:
    explicit LodSelector(LodConfig cfg = {}) : cfg_(cfg) {}

    // Pick the LOD tier for an entity/object at `distance` blocks.
    LodLevel entity(float distance) const;

    // Pick the LOD tier for a chunk at `distance` chunks from the camera.
    LodLevel chunk(float distance) const;

    // Vertices per chunk section at a given LOD (proxy for mesh cost).
    // Full = standard section mesh, Medium = 1/4 vertices, Low = 1/16,
    // None = 0 (culled).
    static uint32_t section_vertex_budget(LodLevel level, uint32_t fullBudget);

    // Whether a particle should be rendered at this LOD (None -> drop).
    static bool render_particle(LodLevel level);

    void set_config(LodConfig cfg) { cfg_ = cfg; }
    LodConfig config() const { return cfg_; }

private:
    LodConfig cfg_;
};

} // namespace obsidian::gameplay::mobile
