// OBSIDIAN - Bedrock chunk decoder implementation.
#include "world/chunks/chunk_decoder.h"
#include "engine/core/encoding/varint.h"
#include "engine/core/encoding/inflate.h"
#include "world/blocks/block_registry.h"

#include <algorithm>
#include <cstring>

namespace obsidian::world {
namespace {

using namespace obsidian::encoding;

int32_t read_runtime_id(ByteReader& r, RuntimeIdEncoding mode) {
    return mode == RuntimeIdEncoding::ZigZagVarInt
        ? read_varint32(r)
        : (int32_t)read_varuint32(r);
}

// Merge a secondary storage layer (waterlogging) into the section.
void apply_overlay(ChunkSection& section, const BlockStorage& overlay) {
    const auto& registry = BlockRegistry::instance();
    std::vector<uint32_t> primary, over;
    section.blocks().expand(primary);
    overlay.expand(over);
    for (uint32_t i = 0; i < 4096; ++i) {
        int32_t ov = (int32_t)over[i];
        const BlockDef* od = registry.byId((uint32_t)ov);
        if (od && od->liquid) {
            int32_t base = (int32_t)primary[i];
            const BlockDef* bd = registry.byId((uint32_t)base);
            if (bd && (bd->air || bd->shape == RenderShape::None)) {
                section.set_block(i & 15, (i >> 4) & 15, (i >> 8) & 15, (uint32_t)ov);
            } else {
                section.set_waterlogged(i & 15, (i >> 4) & 15, (i >> 8) & 15, true);
            }
        } else if (!od || od->air) {
            continue;
        } else {
            // Non-water overlay on air primary replaces it.
            const BlockDef* bd = registry.byId((uint32_t)primary[i]);
            if (!bd || bd->air)
                section.set_block(i & 15, (i >> 4) & 15, (i >> 8) & 15, (uint32_t)ov);
        }
    }
}

} // namespace

size_t decode_subchunk(ByteReader& r, ChunkColumn& column,
                       const ChunkDecodeOptions& opts, int fallbackSectionY,
                       std::string& error) {
    size_t start = r.pos();
    uint8_t version = r.u8();
    uint8_t storageCount = 1;
    int sectionY = fallbackSectionY;
    if (version == 8 || version == 9) {
        storageCount = r.u8();
        if (version == 9) sectionY = (int)r.i8();
    } else if (version != 1) {
        error = "unsupported subchunk version " + std::to_string(version);
        return 0;
    }
    if (storageCount == 0 || storageCount > 16) {
        error = "invalid storage layer count";
        return 0;
    }
    int sectionIdx = sectionY - MIN_SECTION_Y;
    if (sectionIdx < 0 || sectionIdx >= SECTION_COUNT) {
        error = "subchunk Y out of world bounds";
        return 0;
    }
    ChunkSection& section = column.section(sectionIdx);

    for (uint8_t layer = 0; layer < storageCount; ++layer) {
        uint8_t header = r.u8();
        if ((header & 1u) == 0) {
            error = "expected runtime palette in network subchunk";
            return 0;
        }
        uint8_t bits = (uint8_t)(header >> 1);
        BlockStorage storage;
        if (bits == 0) {
            storage.clear(read_runtime_id(r, opts.idEncoding));
        } else {
            const uint8_t kChoices[] = {1, 2, 3, 4, 5, 6, 8, 16};
            if (std::find(std::begin(kChoices), std::end(kChoices), bits) == std::end(kChoices)) {
                error = "invalid bitsPerBlock";
                return 0;
            }
            uint32_t bpw = 32u / bits;
            size_t words = (4096 + bpw - 1) / bpw;
            std::vector<uint32_t> wp(words);
            for (size_t i = 0; i < words; ++i) wp[i] = r.u32();
            uint32_t paletteLen = read_varuint32(r);
            if (paletteLen == 0 || paletteLen > 65536) {
                error = "invalid runtime palette length";
                return 0;
            }
            std::vector<int32_t> palette(paletteLen);
            for (uint32_t i = 0; i < paletteLen; ++i)
                palette[i] = read_runtime_id(r, opts.idEncoding);
            uint32_t mask = (1u << bits) - 1u;
            storage.clear(palette[0]);
            for (uint32_t i = 0; i < 4096; ++i) {
                uint32_t pi = (wp[i / bpw] >> ((i % bpw) * bits)) & mask;
                if (pi >= paletteLen) { error = "palette index out of range"; return 0; }
                int32_t v = palette[pi];
                if (v != palette[0]) {
                    storage.set(i & 15, (i >> 4) & 15, (i >> 8) & 15, v);
                }
            }
        }
        if (layer == 0) {
            section.blocks() = std::move(storage);
            section.set_waterlogged(false);
        } else {
            apply_overlay(section, storage);
        }
    }
    return r.pos() - start;
}

bool decode_chunk_blob(const uint8_t* data, size_t size, ChunkColumn& column,
                       const ChunkDecodeOptions& opts, std::string& error) {
    std::vector<uint8_t> decompressed;
    const uint8_t* p = data;
    size_t n = size;
    if (n >= 6 && data[0] == 0x78 && zlib_decompress(data, n, decompressed)) {
        p = decompressed.data();
        n = decompressed.size();
    }
    ByteReader r(p, n);
    int nextSectionY = MIN_SECTION_Y;
    // Decode subchunks while the next byte looks like a supported version.
    // A valid version byte is 1, 8 or 9.
    while (r.has(1)) {
        uint8_t peek = p[r.pos()];
        if (peek != 1 && peek != 8 && peek != 9) break;
        size_t consumed = decode_subchunk(r, column, opts, nextSectionY, error);
        if (consumed == 0) return false;
        // Recover the section Y actually used from the last decoded subchunk.
        if (peek == 9) {
            // sectionY is at byte offset 2 from subchunk start.
            nextSectionY = (int)(int8_t)p[r.pos() - consumed + 2] + 1;
        } else {
            ++nextSectionY;
        }
    }

    // Trailing data: border blocks (VarInt length) + block entities (NBT).
    // Biome data arrives in 3D biome palettes or via a separate biome packet.
    // If 25*4-byte or 256-byte biome data remains, decode conservatively.
    if (r.has(256)) {
        // Check for a plausible legacy 2D biome array (256 single-byte ids).
        size_t rem = r.remaining();
        if (rem == 256) {
            for (int lx = 0; lx < 16; ++lx)
                for (int lz = 0; lz < 16; ++lz) {
                    uint32_t biome = r.u8();
                    for (int s = 0; s < SECTION_COUNT; ++s)
                        column.section(s).set_biome((uint32_t)lx, 0, (uint32_t)lz, biome);
                }
        }
    }
    column.rebuild_heightmap();
    return true;
}

ChunkDecodeResult decode_level_chunk(const uint8_t* data, size_t size,
                                     const ChunkDecodeOptions& opts) {
    ChunkDecodeResult out;
    out.column.set_residency(ChunkResidency::Absent);
    if (!data || size < 4) { out.error = "packet too short"; return out; }
    try {
        ByteReader r(data, size);
        int cx = read_varint32(r);
        int cz = read_varint32(r);
        out.column.set_pos({cx, cz});
        out.column.set_residency(ChunkResidency::Requested);
        int32_t dimension = read_varint32(r);
        (void)dimension;
        uint32_t subChunkCount = read_varuint32(r);
        if (opts.hasSubChunkLimit) {
            // Newer framing: Optional<int32> SubChunkLimit (presence byte + VarInt).
            uint8_t hasLimit = r.u8();
            if (hasLimit) (void)read_varint32(r);
        } else {
            // Legacy special values: 0x7FFFFFFE (limited), 0x7FFFFFFF (limitless)
            if (subChunkCount == 0x7FFFFFFE || subChunkCount == 0x7FFFFFFF) {
                if (subChunkCount == 0x7FFFFFFE) r.u16(); // HighestSubChunk
                subChunkCount = 0; // subchunks arrive via SubChunk packets
            }
        }
        bool cacheEnabled = r.u8() != 0;
        if (cacheEnabled) {
            uint64_t hashCount = read_varuint64(r);
            if (hashCount > 128) { out.error = "too many blob hashes"; return out; }
            out.blobHashes.resize((size_t)hashCount);
            for (uint64_t i = 0; i < hashCount; ++i) out.blobHashes[(size_t)i] = r.u64();
        }
        uint32_t payloadLen = read_varuint32(r);
        if (payloadLen > r.remaining()) { out.error = "blob length exceeds packet"; return out; }
        const uint8_t* blob = r.ptr_at(r.pos());
        r.skip(payloadLen);
        if (opts.hasClientBiomeUpdate && r.has(1)) {
            out.hasBiomes = r.u8() != 0;
        }
        if (!decode_chunk_blob(blob, payloadLen, out.column, opts, out.error)) return out;
        out.compressed = (payloadLen >= 6 && blob[0] == 0x78);
        out.ok = true;
        out.column.set_residency(ChunkResidency::Resident);
        return out;
    } catch (const std::exception& e) {
        out.error = e.what();
        return out;
    }
}

} // namespace obsidian::world
