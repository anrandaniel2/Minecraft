// =============================================================================
// OBSIDIAN - Bedrock chunk streaming
// -----------------------------------------------------------------------------
// LevelChunk packet codec and streaming client: parses incoming LevelChunk
// game packets, decodes the subchunk payloads, and injects them into the
// resident ChunkManager. Handles the chunk-radius protocol (request ->
// radius update -> chunks) and decompresses zlib-compressed payloads.
// =============================================================================
#pragma once

#include "networking/bedrock/bedrock_packets.h"
#include "world/chunks/chunk_decoder.h"
#include "world/streaming/chunk_manager.h"

#include <cstdint>
#include <vector>

namespace obsidian::net::bedrock {

// Encode a LevelChunk game-packet payload (server-side; used by tests and
// any local server tooling).
std::vector<uint8_t> encode_level_chunk(int cx, int cz, int dimension,
                                        const std::vector<uint8_t>& rawPayload);

// Parse a LevelChunk game-packet payload into decoded chunk data.
struct LevelChunkData {
    int cx = 0, cz = 0;
    int32_t dimension = 0;
    world::ChunkDecodeResult decode;
    bool ok = false;
    std::string error;
};
LevelChunkData parse_level_chunk(const uint8_t* data, size_t size);

// Drives the chunk-streaming side of a Bedrock session: requests the
// initial radius, parses LevelChunk packets, and injects them into the world.
class ChunkStreamer {
public:
    explicit ChunkStreamer(world::ChunkManager& world);

    // Request an initial chunk radius around the spawn position.
    void request_radius(int radius);

    // Handle one LevelChunk game-packet payload: decode + inject.
    bool handle_level_chunk(const uint8_t* data, size_t size);

    // Handle ChunkRadiusUpdated (updates the expected radius).
    void handle_radius_updated(int radius);

    int radius() const { return radius_; }
    size_t chunks_received() const { return chunksReceived_; }

private:
    world::ChunkManager& world_;
    int radius_ = 8;
    size_t chunksReceived_ = 0;
    std::vector<uint8_t> lastRequest_;
};

} // namespace obsidian::net::bedrock
