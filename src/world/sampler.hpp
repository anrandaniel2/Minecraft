#pragma once
// Read interface consumed by the mesher, collision sampler and light
// solver. Implementations adapt ChunkStore (live world) or plain maps
// (unit tests, tooling). All coordinates are world block coordinates and
// block ids are canonical registry ids.
#include <cstdint>

#include "../engine/core/math.hpp"
#include "block_def.hpp"
#include "chunk_store.hpp"

namespace obsidian {

class WorldSampler {
public:
    virtual ~WorldSampler() = default;
    virtual uint32_t block_at(int32_t x, int32_t y, int32_t z) const = 0;
    virtual uint8_t sky_light_at(int32_t x, int32_t y, int32_t z) const { return 15; }
    virtual uint8_t block_light_at(int32_t x, int32_t y, int32_t z) const { return 0; }
    virtual uint32_t biome_at(int32_t x, int32_t y, int32_t z) const { return 1; }
};

class ChunkStoreSampler final : public WorldSampler {
public:
    ChunkStoreSampler(const ChunkStore& store, int32_t dimension, uint32_t default_biome = 1)
        : store_(store), dimension_(dimension), default_biome_(default_biome) {}
    uint32_t block_at(int32_t x, int32_t y, int32_t z) const override {
        return store_.block_at(dimension_, x, y, z);
    }
    uint8_t sky_light_at(int32_t x, int32_t y, int32_t z) const override {
        return store_.light_at(dimension_, x, y, z, true);
    }
    uint8_t block_light_at(int32_t x, int32_t y, int32_t z) const override {
        return store_.light_at(dimension_, x, y, z, false);
    }
    uint32_t biome_at(int32_t x, int32_t y, int32_t z) const override {
        return store_.biome_at(dimension_, x, y, z, default_biome_);
    }

private:
    const ChunkStore& store_;
    int32_t dimension_;
    uint32_t default_biome_;
};

} // namespace obsidian
