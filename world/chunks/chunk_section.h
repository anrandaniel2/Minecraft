// =============================================================================
// OBSIDIAN - Chunk section (16x16x16 block volume + light + biomes)
// =============================================================================
#pragma once

#include "world/chunks/packed_storage.h"
#include "world/blocks/block_registry.h"
#include <array>
#include <vector>
#include <cstdint>

namespace obsidian::world {

// One 16x16x16 section. Block storage is a paletted PackedPalette<4096>;
// block-light and sky-light are 4-bit nibble arrays (2048 bytes each);
// biomes are a 4x4x4 palette (Bedrock modern layout).
class ChunkSection {
public:
    explicit ChunkSection(int index = 0) : index_(index) {}

    int index() const { return index_; }
    void set_index(int i) { index_ = i; }

    uint32_t block(uint32_t x, uint32_t y, uint32_t z) const {
        return blocks_.valueAt(x, y, z);
    }
    void set_block(uint32_t x, uint32_t y, uint32_t z, uint32_t runtimeId) {
        blocks_.set(x, y, z, runtimeId);
    }

    // Block light (0..15) ----------------------------------------------------
    uint8_t block_light(uint32_t x, uint32_t y, uint32_t z) const {
        return get_nibble(blockLight_, (y << 8) | (z << 4) | x);
    }
    void set_block_light(uint32_t x, uint32_t y, uint32_t z, uint8_t v) {
        set_nibble(blockLight_, (y << 8) | (z << 4) | x, v & 0x0F);
    }
    // Sky light (0..15) -------------------------------------------------------
    uint8_t sky_light(uint32_t x, uint32_t y, uint32_t z) const {
        return get_nibble(skyLight_, (y << 8) | (z << 4) | x);
    }
    void set_sky_light(uint32_t x, uint32_t y, uint32_t z, uint8_t v) {
        set_nibble(skyLight_, (y << 8) | (z << 4) | x, v & 0x0F);
    }

    // Biomes (4x4x4) ----------------------------------------------------------
    uint32_t biome(uint32_t x, uint32_t y, uint32_t z) const {
        return biomes_.valueAt(x >> 2, y >> 2, z >> 2);
    }
    void set_biome(uint32_t x, uint32_t y, uint32_t z, uint32_t biomeId) {
        biomes_.set(x >> 2, y >> 2, z >> 2, biomeId);
    }
    const BiomeStorage& biome_storage() const { return biomes_; }
    BiomeStorage& biome_storage() { return biomes_; }

    const BlockStorage& blocks() const { return blocks_; }
    BlockStorage& blocks() { return blocks_; }

    // Waterlogged flag from the secondary storage layer (lazily allocated).
    bool waterlogged(uint32_t x, uint32_t y, uint32_t z) const {
        if (waterlogged_.empty()) return false;
        return waterlogged_[(y << 8) | (z << 4) | x] != 0;
    }
    void set_waterlogged(bool v) {
        if (!v) { waterlogged_.clear(); return; }
        if (waterlogged_.empty()) waterlogged_.assign(4096, 1);
        else std::fill(waterlogged_.begin(), waterlogged_.end(), 1);
    }
    void set_waterlogged(uint32_t x, uint32_t y, uint32_t z, bool v) {
        if (waterlogged_.empty() && !v) return;
        if (waterlogged_.empty()) waterlogged_.assign(4096, 0);
        waterlogged_[(y << 8) | (z << 4) | x] = v ? 1 : 0;
    }

    bool is_empty() const {
        if (!blocks_.is_uniform()) return false;
        return blocks_.uniform_value() == 0; // air
    }

    // Serialize the block storage (Bedrock subchunk block-storage format).
    void serialize_blocks(encoding::ByteWriter& w) const { blocks_.serialize(w); }
    void deserialize_blocks(encoding::ByteReader& r) { blocks_ = BlockStorage::deserialize(r); }

private:
    static uint8_t get_nibble(const std::array<uint8_t, 2048>& arr, uint32_t i) {
        uint32_t byte = i >> 1;
        if (i & 1) return (arr[byte] >> 4) & 0x0F;
        return arr[byte] & 0x0F;
    }
    static void set_nibble(std::array<uint8_t, 2048>& arr, uint32_t i, uint8_t v) {
        uint32_t byte = i >> 1;
        if (i & 1) arr[byte] = (uint8_t)((arr[byte] & 0x0F) | (v << 4));
        else       arr[byte] = (uint8_t)((arr[byte] & 0xF0) | (v & 0x0F));
    }

    int index_ = 0;
    BlockStorage blocks_;
    BiomeStorage biomes_;
    std::array<uint8_t, 2048> blockLight_{};
    std::array<uint8_t, 2048> skyLight_{};
    std::vector<uint8_t> waterlogged_;
};

} // namespace obsidian::world
