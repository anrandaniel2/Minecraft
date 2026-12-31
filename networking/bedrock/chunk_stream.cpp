// OBSIDIAN - Bedrock chunk streaming implementation.
#include "networking/bedrock/chunk_stream.h"

#include "engine/core/encoding/inflate.h"

namespace obsidian::net::bedrock {

using obsidian::encoding::ByteWriter;
using obsidian::encoding::write_varint32;
using obsidian::encoding::write_varuint32;
using obsidian::encoding::write_varuint64;

std::vector<uint8_t> encode_level_chunk(int cx, int cz, int dimension,
                                        const std::vector<uint8_t>& rawPayload) {
    ByteWriter w;
    write_varint32(w, cx);
    write_varint32(w, cz);
    write_varint32(w, dimension);
    write_varuint32(w, 0);        // subchunk count (legacy framing)
    w.u8(0);                      // cache enabled = false
    write_varuint32(w, (uint32_t)rawPayload.size());
    w.bytes(rawPayload.data(), rawPayload.size());
    return w.data();
}

LevelChunkData parse_level_chunk(const uint8_t* data, size_t size) {
    LevelChunkData out;
    try {
        obsidian::encoding::ByteReader r(data, size);
        out.cx = (int)obsidian::encoding::read_varint32(r);
        out.cz = (int)obsidian::encoding::read_varint32(r);
        out.dimension = obsidian::encoding::read_varint32(r);
        out.decode = obsidian::world::decode_level_chunk(data, size);
        out.ok = out.decode.ok;
        out.error = out.decode.error;
        return out;
    } catch (const std::exception& e) {
        out.error = e.what();
        return out;
    }
}

ChunkStreamer::ChunkStreamer(world::ChunkManager& world) : world_(world) {}

void ChunkStreamer::request_radius(int radius) {
    radius_ = radius;
    ByteWriter w;
    write_varint32(w, radius);
    // Handed to the session as a raw game packet (IDRequestChunkRadius).
    lastRequest_ = w.data();
}

bool ChunkStreamer::handle_level_chunk(const uint8_t* data, size_t size) {
    LevelChunkData parsed = parse_level_chunk(data, size);
    if (!parsed.ok) return false;
    world::ChunkColumn& col = world_.get_or_create(parsed.cx, parsed.cz);
    col = parsed.decode.column; // inject the decoded column
    ++chunksReceived_;
    return true;
}

void ChunkStreamer::handle_radius_updated(int radius) { radius_ = radius; }

} // namespace obsidian::net::bedrock
