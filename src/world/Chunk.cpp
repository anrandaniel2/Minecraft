#include "world/Chunk.h"
#include "core/Log.h"

#include <algorithm>
#include <cstring>

namespace obsidian::world {
namespace {

bool isPackedBits(uint8_t b) {
    return b == 1 || b == 2 || b == 3 || b == 4 || b == 5 || b == 6 || b == 8 || b == 16;
}
size_t wordCount(uint8_t bits) {
    int perWord = 32 / bits;
    return size_t((kSubChunkBlocks + perWord - 1) / perWord);
}

bool readPalettedStorage(Reader& r, bool persistent, std::span<const uint8_t> all,
                         uint32_t airRuntimeId, const PersistentBlockResolver& resolver,
                         PalettedStorage& out) {
    auto readEntry = [&](uint32_t& value) -> bool {
        if (persistent) {
            size_t consumed = 0;
            try {
                nbt::Value tag = nbt::parse(std::span<const uint8_t>(r.ptr(), r.remaining()), &consumed);
                r.skip(consumed);
                value = resolver ? resolver(tag) : airRuntimeId;
                return true;
            } catch (...) {
                return false;
            }
        }
        value = static_cast<uint32_t>(r.vari32());
        return true;
    };

    uint8_t header = r.u8();
    uint8_t bits = header >> 1;
    if (bits == 0 || bits == 0x7f) {
        uint32_t value = airRuntimeId;
        if (!readEntry(value)) return false;
        out = PalettedStorage::uniform(value);
        return true;
    }
    if (!isPackedBits(bits)) return false;
    size_t words = wordCount(bits);
    if (r.remaining() < words * 4) return false;
    out.bits = bits;
    out.words.resize(words);
    for (size_t i = 0; i < words; ++i) out.words[i] = r.u32le();

    int32_t palLen = r.vari32();
    if (palLen <= 0) {
        out.palette = {airRuntimeId};
        return true;
    }
    int maxLen = std::min(1 << bits, kMaxPaletteEntries);
    palLen = std::min(palLen, maxLen);
    out.palette.clear();
    out.palette.reserve(size_t(palLen));
    for (int i = 0; i < palLen; ++i) {
        uint32_t value = airRuntimeId;
        if (!readEntry(value)) return false;
        out.palette.push_back(value);
    }
    return true;
}

} // namespace

void PalettedStorage::repack(uint8_t newBits) {
    if (newBits == bits || newBits > 16) return;
    std::vector<uint32_t> old = std::move(words);
    std::vector<uint32_t> nw;
    if (newBits > 0) {
        int perWord = 32 / newBits;
        nw.assign(size_t((kSubChunkBlocks + perWord - 1) / perWord), 0);
        uint32_t mask = (1u << newBits) - 1u;
        for (int i = 0; i < kSubChunkBlocks; ++i) {
            uint32_t idx = 0;
            if (bits > 0) {
                int perOld = 32 / bits;
                size_t w = size_t(i / perOld);
                int slot = i % perOld;
                if (w < old.size()) idx = (old[w] >> (slot * bits)) & ((1u << bits) - 1u);
            }
            idx = std::min(idx, uint32_t(palette.size() ? palette.size() - 1 : 0));
            size_t nword = size_t(i / perWord);
            int nslot = i % perWord;
            nw[nword] |= (idx & mask) << (nslot * newBits);
        }
    }
    bits = newBits;
    words = std::move(nw);
}

void SubChunk::setBlock(uint8_t x, uint8_t y, uint8_t z, uint32_t runtimeId, uint8_t layer) {
    if (layer >= layers.size()) layers.resize(size_t(layer) + 1, PalettedStorage::uniform(0));
    layers[layer].set(linearIndex(x, y, z), runtimeId);
}

bool SubChunk::hasBlock(uint8_t x, uint8_t y, uint8_t z, uint8_t layer) const {
    return block(x, y, z, layer) != 0;
}

bool decodeSubChunk(Reader& r, uint32_t airRuntimeId, SubChunk& out,
                    const PersistentBlockResolver& resolver) {
    out = SubChunk{};
    uint8_t version = r.u8();
    out.version = version;
    if (version == 0 || (version >= 2 && version <= 7)) {
        r.skip(kLegacySubChunkBytes);
        return true;
    }
    if (version == 1 || version > 10) return false;
    size_t storageCount = version > 7 ? size_t(std::min<int>(r.u8(), 2)) : 1;
    if (version > 8) out.yIndex = static_cast<int8_t>(r.u8());
    out.layers.reserve(storageCount);
    for (size_t i = 0; i < storageCount; ++i) {
        PalettedStorage storage;
        if (!readPalettedStorage(r, false, {}, airRuntimeId, resolver, storage)) return false;
        out.layers.push_back(std::move(storage));
    }
    return true;
}

bool decodeSubChunkPayload(std::span<const uint8_t> bytes, uint32_t airRuntimeId, SubChunk& out,
                           const PersistentBlockResolver& resolver) {
    Reader r(bytes);
    return decodeSubChunk(r, airRuntimeId, out, resolver);
}

bool decodeBiomeColumn(Reader& r, int32_t baseSubChunkY, uint32_t count, BiomeColumn& out) {
    out = BiomeColumn{};
    out.baseSubChunkY = baseSubChunkY;
    out.storages.resize(count, PalettedStorage::uniform(0));
    for (uint32_t i = 0; i < count && r.remaining(); ++i) {
        PalettedStorage storage;
        if (!readPalettedStorage(r, false, {}, 0, {}, storage)) {
            out.storages.resize(i);
            break;
        }
        out.storages[i] = std::move(storage);
    }
    return true;
}

bool decodeSubChunkPrefix(std::span<const uint8_t> payload, uint32_t airRuntimeId, Chunk& out,
                          const PersistentBlockResolver& resolver) {
    Reader r(payload);
    uint32_t count = std::min<uint32_t>(kMaxSubChunks, uint32_t(out.subChunks.size()));
    for (uint32_t i = 0; i < count && r.remaining(); ++i) {
        SubChunk sc;
        if (!decodeSubChunk(r, airRuntimeId, sc, resolver)) return false;
        if (sc.yIndex && *sc.yIndex != out.minSubChunkY + int32_t(i)) {
            out.subChunks[i].reset();
        } else if (!sc.layers.empty()) {
            out.subChunks[i] = std::make_shared<const SubChunk>(std::move(sc));
        } else {
            out.subChunks[i].reset();
        }
    }
    return true;
}

bool decodeLevelChunk(int32_t x, int32_t z, int32_t minSubChunkY, uint32_t subChunkCount,
                      std::span<const uint8_t> payload, uint32_t airRuntimeId, Chunk& out,
                      const PersistentBlockResolver& resolver) {
    out = Chunk{};
    out.x = x; out.z = z;
    out.minSubChunkY = minSubChunkY;
    subChunkCount = std::min<uint32_t>(subChunkCount, kMaxSubChunks);
    out.subChunks.resize(subChunkCount);
    Reader r(payload);
    // Vanilla indexes inline sub-chunks by counter & 0xff.
    for (uint32_t i = 0; i < subChunkCount; ++i) {
        uint32_t slot = i & 0xff;
        if (slot >= subChunkCount) continue;
        if (r.remaining() == 0) break;
        SubChunk sc;
        if (!decodeSubChunk(r, airRuntimeId, sc, resolver)) {
            Log::warn("LevelChunk(" + std::to_string(x) + "," + std::to_string(z) +
                      "): invalid subchunk at slot " + std::to_string(i));
            return false;
        }
        if (sc.yIndex && *sc.yIndex != minSubChunkY + int32_t(slot)) {
            out.subChunks[slot].reset();
        } else if (!sc.layers.empty()) {
            out.subChunks[slot] = std::make_shared<const SubChunk>(std::move(sc));
        }
    }
    if (!decodeBiomeColumn(r, minSubChunkY, subChunkCount, out.biomes)) {
        Log::warn("LevelChunk: failed biome column decode");
    }
    // Remaining bytes: border blocks (u8 count + count bytes), then sequential block entity NBTs.
    try {
        uint32_t borderCount = r.u8();
        r.skip(size_t(borderCount));
        out.blockEntities = nbt::Value::array();
        while (r.remaining()) {
            size_t consumed = 0;
            nbt::Value tag = nbt::parse(std::span<const uint8_t>(r.ptr(), r.remaining()), &consumed);
            if (consumed == 0) break;
            r.skip(consumed);
            out.blockEntities.push_back(std::move(tag));
        }
    } catch (...) {
        // Block entities are optional for meshing; keep decoded sub-chunks.
    }
    out.ready = true;
    return true;
}

} // namespace obsidian::world
