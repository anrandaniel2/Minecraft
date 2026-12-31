#pragma once
#include "world/Chunk.h"
#include "world/BlockRegistry.h"
#include <array>
#include <cstdint>
#include <vector>

namespace obsidian::world {

struct LightData {
    int32_t minY = 0;
    int32_t height = 0; // in blocks
    std::vector<uint8_t> sky;   // packed two 4-bit levels per byte
    std::vector<uint8_t> block; // packed two 4-bit levels per byte

    static uint8_t packNibbles(uint8_t lo, uint8_t hi) { return uint8_t((lo & 15) | ((hi & 15) << 4)); }
    uint8_t getSky(int x, int y, int z) const {
        if (x < 0 || x >= 16 || z < 0 || z >= 16) return 15;
        int ly = y - minY;
        if (ly < 0 || ly >= height) return 0;
        size_t idx = (size_t((x * 16 + z) * height + ly)) / 2;
        uint8_t b = sky[idx];
        return (ly & 1) ? (b >> 4) : (b & 15);
    }
    uint8_t getBlock(int x, int y, int z) const {
        if (x < 0 || x >= 16 || z < 0 || z >= 16) return 0;
        int ly = y - minY;
        if (ly < 0 || ly >= height) return 0;
        size_t idx = (size_t((x * 16 + z) * height + ly)) / 2;
        uint8_t b = block[idx];
        return (ly & 1) ? (b >> 4) : (b & 15);
    }
    void setSky(int x, int y, int z, uint8_t v) {
        int ly = y - minY;
        if (x < 0 || x >= 16 || z < 0 || z >= 16 || ly < 0 || ly >= height) return;
        size_t idx = (size_t((x * 16 + z) * height + ly)) / 2;
        uint8_t& b = sky[idx];
        b = (ly & 1) ? uint8_t((b & 15) | ((v & 15) << 4)) : uint8_t((b & 0xf0) | (v & 15));
    }
    void setBlock(int x, int y, int z, uint8_t v) {
        int ly = y - minY;
        if (x < 0 || x >= 16 || z < 0 || z >= 16 || ly < 0 || ly >= height) return;
        size_t idx = (size_t((x * 16 + z) * height + ly)) / 2;
        uint8_t& b = block[idx];
        b = (ly & 1) ? uint8_t((b & 15) | ((v & 15) << 4)) : uint8_t((b & 0xf0) | (v & 15));
    }
};

struct NeighborChunks {
    const Chunk* west = nullptr;  // x - 1
    const Chunk* east = nullptr;  // x + 1
    const Chunk* north = nullptr; // z - 1
    const Chunk* south = nullptr; // z + 1
};

// Computes skylight and blocklight for a chunk using Cinnabar-style flood fill.
LightData computeLighting(const Chunk& chunk, const BlockRegistry& registry,
                          const NeighborChunks& neighbors = {}, float skyBrightness = 15.0f);

} // namespace obsidian::world
