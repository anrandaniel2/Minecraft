#pragma once
#include "world/Chunk.h"
#include "world/BlockRegistry.h"
#include "world/Lighting.h"
#include <mutex>
#include <shared_mutex>
#include <unordered_map>
#include <vector>

namespace obsidian::world {

inline int64_t chunkKey(int32_t x, int32_t z) {
    return (int64_t(uint32_t(x)) << 32) | uint32_t(z);
}

struct ChunkRecord {
    std::shared_ptr<const Chunk> chunk;
    std::shared_ptr<const LightData> light;
    uint32_t revision = 0;
    bool needsLight = true;
    bool needsMesh = true;
};

class World {
public:
    void reset();
    void setBlockRegistry(BlockRegistry registry) { registry_ = std::move(registry); }
    const BlockRegistry& registry() const { return registry_; }
    BlockRegistry& registry() { return registry_; }

    void putChunk(int32_t x, int32_t z, std::shared_ptr<const Chunk> chunk);
    void removeChunk(int32_t x, int32_t z);
    std::shared_ptr<const Chunk> chunk(int32_t x, int32_t z) const;
    std::shared_ptr<const LightData> light(int32_t x, int32_t z) const;
    void setLight(int32_t x, int32_t z, std::shared_ptr<const LightData> light);
    void clearMeshFlag(int32_t x, int32_t z);

    uint32_t blockAt(int32_t wx, int32_t wy, int32_t wz) const;
    void setBlock(int32_t wx, int32_t wy, int32_t wz, uint32_t runtimeId, uint8_t layer = 0);

    size_t chunkCount() const;
    std::vector<std::pair<int32_t, int32_t>> chunkCoords() const;
    void setSkyBrightness(float v) { skyBrightness_ = v; }
    float skyBrightness() const { return skyBrightness_; }
    int32_t minSubChunkY() const { return minSubChunkY_; }
    void setMinSubChunkY(int32_t y) { minSubChunkY_ = y; }

    // Packed snapshot of all dirty chunks (for pipeline workers, safe to read without lock).
    struct Neighborhood {
        std::shared_ptr<const Chunk> center;
        std::shared_ptr<const Chunk> west, east, north, south;
        NeighborChunks asNeighbors() const {
            return {west.get(), east.get(), north.get(), south.get()};
        }
    };
    Neighborhood neighborhood(int32_t x, int32_t z) const;

private:
    mutable std::shared_mutex mu_;
    std::unordered_map<int64_t, ChunkRecord> chunks_;
    BlockRegistry registry_;
    float skyBrightness_ = 15.0f;
    int32_t minSubChunkY_ = -64;
};

} // namespace obsidian::world
