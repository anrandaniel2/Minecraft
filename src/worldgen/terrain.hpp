#pragma once
// Deterministic offline terrain generator for local/singleplayer play
// and headless demos. This is NOT a server-chunk source: multiplayer
// terrain arrives through the session/bridge decode path. The generator
// exists so the client is playable end-to-end (world -> mesh -> physics)
// with no server and no shipped assets.
#include <cstdint>

#include "../world/chunk_store.hpp"

namespace obsidian {

class TerrainGenerator {
public:
    explicit TerrainGenerator(uint64_t seed = 0x4F6273696469616eULL) : seed_(seed) {}

    uint64_t seed() const { return seed_; }
    // Surface height (top solid block Y) at a world column.
    int32_t surface_height(int32_t x, int32_t z) const;
    bool is_ocean(int32_t x, int32_t z) const { return surface_height(x, z) < sea_level(); }
    static constexpr int32_t sea_level() { return 62; }

    // Generates the full column (all dimension sections) for chunk (cx,cz).
    void generate_column(ChunkStore& store, int32_t dimension, int32_t cx, int32_t cz) const;
    // Generates a square of columns with chunk coords in [center-r, center+r].
    void generate_area(ChunkStore& store, int32_t dimension, int32_t center_cx,
                       int32_t center_cz, int32_t radius_chunks) const;

private:
    uint64_t hash2(int64_t x, int64_t z, uint64_t salt) const;
    double value_noise(int32_t x, int32_t z, int32_t scale, uint64_t salt) const;
    uint64_t seed_;
};

} // namespace obsidian
