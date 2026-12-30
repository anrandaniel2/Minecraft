// =============================================================================
// OBSIDIAN - Bedrock chunk decoder
// -----------------------------------------------------------------------------
// Decodes LevelChunkPacket framing and subchunk payloads (versions 1, 8, 9)
// into resident ChunkColumn objects. Handles:
//   - zlib-compressed or raw blob payloads
//   - multiple storage layers per subchunk (primary + waterlogged overlay)
//   - runtime block palettes (legacy unsigned & modern ZigZag hashed IDs)
//   - 3D biome palettes (4x4x4 cells) and legacy 2D biome arrays
//   - client blob-cache hashes (for milestone 7 cache negotiation)
// =============================================================================
#pragma once

#include "world/chunks/chunk_column.h"
#include "engine/core/encoding/byte_stream.h"
#include <string>
#include <vector>
#include <cstdint>

namespace obsidian::world {

struct ChunkDecodeOptions {
    RuntimeIdEncoding idEncoding = RuntimeIdEncoding::ZigZagVarInt;
    int dimension = 0;                  // 0 overworld, 1 nether, 2 end
    uint32_t protocolVersion = 712;     // target Bedrock protocol version
    bool hasSubChunkLimit = false;      // newer LevelChunk framing
    bool hasClientBiomeUpdate = false;  // newer LevelChunk framing
};

struct ChunkDecodeResult {
    ChunkColumn column;
    bool ok = false;
    bool hasBiomes = false;
    bool compressed = false;
    std::string error;
    std::vector<uint64_t> blobHashes;   // for client blob-cache negotiation
};

// Decode a full LevelChunk packet payload (starting at chunk X VarInt).
ChunkDecodeResult decode_level_chunk(const uint8_t* data, size_t size,
                                     const ChunkDecodeOptions& opts = {});

// Decode just the subchunk+biome blob (after packet header fields).
// On success, fills `column` and advances nothing (uses a local cursor).
bool decode_chunk_blob(const uint8_t* data, size_t size, ChunkColumn& column,
                       const ChunkDecodeOptions& opts, std::string& error);

// Decode a single subchunk (version 1/8/9) starting at `version` byte.
// Returns number of bytes consumed, or 0 on failure (see error).
size_t decode_subchunk(encoding::ByteReader& r, ChunkColumn& column,
                       const ChunkDecodeOptions& opts, int fallbackSectionY,
                       std::string& error);

} // namespace obsidian::world
