#pragma once

#include "world/chunk.h"

#include <cstdint>

namespace obsidian {

struct WorldOptions {
    std::uint64_t seed = 0x4f62736964616eULL;
    int dimension = 0;
    std::string name = "Obsidian World";
    bool generate_structures = true;
};

class TerrainGenerator {
public:
    explicit TerrainGenerator(WorldOptions options = {}) : options_(options) {}
    const WorldOptions& options() const { return options_; }
    void set_options(WorldOptions options) { options_ = std::move(options); }

    int height(int x, int z) const;
    std::uint32_t block_at(int x, int y, int z) const;
    Chunk generate_chunk(const ChunkKey& key) const;
    std::uint8_t biome_at(int x, int z) const;

private:
    WorldOptions options_;
    float noise(int x, int z, int octave) const;
};

} // namespace obsidian
