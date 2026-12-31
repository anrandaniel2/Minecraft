#pragma once
#include "core/Buffer.h"
#include "core/Nbt.h"
#include <array>
#include <cstdint>
#include <memory>
#include <functional>
#include <optional>
#include <vector>

namespace obsidian::world {

inline constexpr int kChunkWidth = 16;
inline constexpr int kSubChunkHeight = 16;
inline constexpr int kSubChunkBlocks = 4096;
inline constexpr int kMaxSubChunks = 64;
inline constexpr int kPackedBits[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
inline constexpr int kMaxPaletteEntries = 4096;
inline constexpr size_t kLegacySubChunkBytes = kSubChunkBlocks + kSubChunkBlocks / 2;

inline constexpr int linearIndex(uint8_t x, uint8_t y, uint8_t z) {
    return (int(x) * 16 + int(z)) * 16 + int(y);
}

// Bedrock packed storage: little-endian 32-bit words, each holding floor(32/bits) entries,
// followed by a varint palette length and varint palette entries.
struct PalettedStorage {
    uint8_t bits = 0;
    std::vector<uint32_t> words;
    std::vector<uint32_t> palette;

    static PalettedStorage uniform(uint32_t value) {
        PalettedStorage s;
        s.bits = 0;
        s.palette = {value};
        return s;
    }
    uint32_t get(int linear) const {
        if (palette.empty()) return 0;
        if (bits == 0 || words.empty()) return palette[0];
        uint32_t mask = bits == 32 ? 0xffffffffu : ((1u << bits) - 1u);
        int perWord = 32 / bits;
        int word = linear / perWord;
        int slot = linear % perWord;
        if (size_t(word) >= words.size()) return palette[0];
        uint32_t idx = (words[word] >> (slot * bits)) & mask;
        return idx < palette.size() ? palette[idx] : palette[0];
    }
    void set(int linear, uint32_t value) {
        int idx = -1;
        for (size_t i = 0; i < palette.size(); ++i) if (palette[i] == value) { idx = int(i); break; }
        if (idx < 0) {
            idx = int(palette.size());
            palette.push_back(value);
            if (bits == 0 || (idx >= (1 << bits) && bits < 16)) {
                uint8_t nb = bits;
                while (nb < 16 && idx >= (1 << nb)) ++nb;
                if (nb != bits) repack(nb);
            }
        }
        if (bits == 0 || words.empty()) return;
        uint32_t mask = (1u << bits) - 1u;
        int perWord = 32 / bits;
        int word = linear / perWord;
        int slot = linear % perWord;
        if (size_t(word) >= words.size()) words.resize(size_t(word) + 1, 0);
        words[word] = (words[word] & ~(mask << (slot * bits))) | ((uint32_t(idx) & mask) << (slot * bits));
    }
    void repack(uint8_t newBits);
};

struct SubChunk {
    uint8_t version = 9;
    std::optional<int8_t> yIndex;
    std::vector<PalettedStorage> layers;

    uint32_t block(uint8_t x, uint8_t y, uint8_t z, uint8_t layer = 0) const {
        if (layer >= layers.size()) return 0;
        return layers[layer].get(linearIndex(x, y, z));
    }
    void setBlock(uint8_t x, uint8_t y, uint8_t z, uint32_t runtimeId, uint8_t layer = 0);
    bool hasBlock(uint8_t x, uint8_t y, uint8_t z, uint8_t layer = 0) const;
};

struct BiomeColumn {
    int32_t baseSubChunkY = 0;
    std::vector<PalettedStorage> storages;

    uint32_t biomeAt(int32_t subChunkY, uint8_t x, uint8_t y, uint8_t z) const {
        int slot = subChunkY - baseSubChunkY;
        if (slot < 0 || size_t(slot) >= storages.size()) return 0;
        // 4x4x4 grid of 4-block cells, stored in the same 4096-cell layout (low 64 used).
        int cell = ((int(x) >> 2) * 16 + (int(z) >> 2)) * 16 + (int(y) >> 2);
        return storages[slot].get(cell);
    }
};

struct Chunk {
    int32_t x = 0, z = 0;
    int32_t minSubChunkY = 0;
    std::vector<std::shared_ptr<const SubChunk>> subChunks; // indexed slot = y - minSubChunkY
    BiomeColumn biomes;
    nbt::Value blockEntities; // decoded NBT tail (array of compounds)
    uint64_t hash = 0;
    bool ready = false;

    const SubChunk* subChunkAt(int32_t y) const {
        int slot = y - minSubChunkY;
        if (slot < 0 || size_t(slot) >= subChunks.size()) return nullptr;
        return subChunks[slot].get();
    }
    uint32_t blockAt(int32_t y, uint8_t x, uint8_t by, uint8_t z, uint8_t layer = 0) const {
        const SubChunk* sc = subChunkAt(y);
        return sc ? sc->block(x, by, z, layer) : 0;
    }
};

// Exact Bedrock v8/v9 sub-chunk decoder matching Cinnabar's world crate.
using PersistentBlockResolver = std::function<uint32_t(const nbt::Value&)>;
bool decodeSubChunk(Reader& r, uint32_t airRuntimeId, SubChunk& out,
                    const PersistentBlockResolver& resolver = {});
bool decodeSubChunkPayload(std::span<const uint8_t> bytes, uint32_t airRuntimeId, SubChunk& out,
                           const PersistentBlockResolver& resolver = {});

// Full inline LevelChunk payload: sub-chunks, biomes, border blocks, block entities.
bool decodeLevelChunk(int32_t x, int32_t z, int32_t minSubChunkY, uint32_t subChunkCount,
                      std::span<const uint8_t> payload, uint32_t airRuntimeId, Chunk& out,
                      const PersistentBlockResolver& resolver = {});

// Decodes only the block sub-chunk prefix (request-mode LevelChunk).
bool decodeSubChunkPrefix(std::span<const uint8_t> payload, uint32_t airRuntimeId, Chunk& out,
                          const PersistentBlockResolver& resolver = {});

bool decodeBiomeColumn(Reader& r, int32_t baseSubChunkY, uint32_t count, BiomeColumn& out);

} // namespace obsidian::world
