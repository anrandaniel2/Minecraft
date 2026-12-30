// =============================================================================
// OBSIDIAN - VarInt / ZigZag / VarLong encoding (Bedrock/Minecraft convention)
// =============================================================================
#pragma once

#include "engine/core/encoding/byte_stream.h"
#include <cstdint>
#include <string>

namespace obsidian::encoding {

// Unsigned VarInt (LEB128-style, 32-bit domain) used for palette lengths etc.
inline void write_varuint32(ByteWriter& w, uint32_t value) {
    uint32_t v = value;
    do {
        uint8_t b = v & 0x7F;
        v >>= 7;
        if (v) b |= 0x80;
        w.u8(b);
    } while (v);
}

inline uint32_t read_varuint32(ByteReader& r) {
    uint32_t result = 0;
    int shift = 0;
    for (;;) {
        uint8_t b = r.u8();
        result |= (uint32_t)(b & 0x7F) << shift;
        if (!(b & 0x80)) break;
        shift += 7;
        if (shift > 35) throw std::runtime_error("VarInt too long");
    }
    return result;
}

// Signed VarInt via ZigZag encoding: 0->0, -1->1, 1->2, -2->3, ...
inline int32_t zigzag_decode(uint32_t n) { return (int32_t)((n >> 1) ^ (~(n & 1) + 1)); }
inline uint32_t zigzag_encode(int32_t n) { return (uint32_t)((n << 1) ^ (n >> 31)); }

inline void write_varint32(ByteWriter& w, int32_t value) {
    write_varuint32(w, zigzag_encode(value));
}
inline int32_t read_varint32(ByteReader& r) {
    return zigzag_decode(read_varuint32(r));
}

// VarLong (64-bit) variants.
inline void write_varuint64(ByteWriter& w, uint64_t value) {
    uint64_t v = value;
    do {
        uint8_t b = v & 0x7F;
        v >>= 7;
        if (v) b |= 0x80;
        w.u8(b);
    } while (v);
}
inline uint64_t read_varuint64(ByteReader& r) {
    uint64_t result = 0;
    int shift = 0;
    for (;;) {
        uint8_t b = r.u8();
        result |= (uint64_t)(b & 0x7F) << shift;
        if (!(b & 0x80)) break;
        shift += 7;
        if (shift > 70) throw std::runtime_error("VarLong too long");
    }
    return result;
}
inline int64_t zigzag64_decode(uint64_t n) { return (int64_t)((n >> 1) ^ (~(n & 1) + 1)); }
inline uint64_t zigzag64_encode(int64_t n) { return (uint64_t)((n << 1) ^ (n >> 63)); }
inline void write_varint64(ByteWriter& w, int64_t value) {
    write_varuint64(w, zigzag64_encode(value));
}
inline int64_t read_varint64(ByteReader& r) {
    return zigzag64_decode(read_varuint64(r));
}

} // namespace obsidian::encoding
