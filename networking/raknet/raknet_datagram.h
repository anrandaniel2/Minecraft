// =============================================================================
// OBSIDIAN - RakNet datagram & frame encoding (reliability layer wire format)
// -----------------------------------------------------------------------------
// Datagram: | 0x80|0x04 flag | sequence u24 BE | frames... |
// Frame:    | reliability<<5 [|0x10 split] | length u16 BE<<3 |
//           | [messageIndex u24] [sequenceIndex u24] [orderIndex u24 + channel]
//           | [splitCount u32, splitID u16, splitIndex u32] | payload |
// ACK/NACK: | 0x40/0x20 | recordCount u16 BE | records... (0x00 single u24 /
//           0x01 range first u24, last u24) |
// All sequence/message/order counters wrap modulo 2^24; comparisons use half-
// window arithmetic exactly like the reference implementations.
// =============================================================================
#pragma once

#include "engine/core/encoding/byte_stream.h"
#include "networking/raknet/raknet_messages.h"

#include <algorithm>
#include <optional>
#include <vector>

namespace obsidian::net::raknet {

// Datagram flag bits.
constexpr uint8_t kFlagDatagram = 0x80;
constexpr uint8_t kFlagACK = 0x40;
constexpr uint8_t kFlagNACK = 0x20;
constexpr uint8_t kFlagValid = 0x04; // combined into every valid datagram flag
// Frame header bits.
constexpr uint8_t kFrameSplitFlag = 0x10;

// Reliability levels (RakNet enum values).
enum Reliability : uint8_t {
    Unreliable = 0,
    UnreliableSequenced = 1,
    Reliable = 2,
    ReliableOrdered = 3,
    ReliableSequenced = 4,
};
inline bool is_reliable(uint8_t r) { return r == Reliable || r == ReliableOrdered || r == ReliableSequenced; }
inline bool is_sequenced(uint8_t r) { return r == UnreliableSequenced || r == ReliableSequenced; }
inline bool is_ordered(uint8_t r) { return is_sequenced(r) || r == ReliableOrdered; }

// Wrapped 24-bit comparison: true when b is "after" a in sequence order.
inline bool seq_after(uint32_t a, uint32_t b) {
    uint32_t diff = (b - a) & 0xFFFFFF;
    return diff != 0 && diff < 0x800000;
}

// One encapsulated frame.
struct Frame {
    uint8_t reliability = Unreliable;
    std::vector<uint8_t> payload;
    bool split = false;
    uint32_t splitCount = 0;
    uint32_t splitIndex = 0;
    uint16_t splitId = 0;
    uint32_t messageIndex = 0;
    uint32_t sequenceIndex = 0;
    uint32_t orderIndex = 0;
    uint8_t orderChannel = 0;
};

// Wire size of an encoded frame (used for datagram packing).
inline size_t frame_wire_size(const Frame& f) {
    size_t n = 3; // header + length
    if (is_reliable(f.reliability)) n += 3;
    if (is_sequenced(f.reliability)) n += 3;
    if (is_ordered(f.reliability)) n += 4;
    if (f.split) n += 10;
    return n + f.payload.size();
}

inline void write_frame(ByteWriter& w, const Frame& f) {
    uint8_t header = (uint8_t)(f.reliability << 5);
    if (f.split) header |= kFrameSplitFlag;
    w.u8(header);
    w.u16((uint16_t)(f.payload.size() << 3));
    if (is_reliable(f.reliability)) write_u24(w, f.messageIndex);
    if (is_sequenced(f.reliability)) write_u24(w, f.sequenceIndex);
    if (is_ordered(f.reliability)) { write_u24(w, f.orderIndex); w.u8(f.orderChannel); }
    if (f.split) {
        w.u32(f.splitCount);
        w.u16(f.splitId);
        w.u32(f.splitIndex);
    }
    w.bytes(f.payload.data(), f.payload.size());
}

inline bool read_frame(ByteReader& r, Frame& f) {
    if (!r.has(3)) return false;
    uint8_t header = r.u8();
    f.reliability = (header >> 5) & 7;
    f.split = (header & kFrameSplitFlag) != 0;
    uint32_t len = (uint32_t)r.u16() >> 3;
    if (len == 0) return false;
    if (is_reliable(f.reliability)) f.messageIndex = read_u24(r);
    if (is_sequenced(f.reliability)) f.sequenceIndex = read_u24(r);
    if (is_ordered(f.reliability)) { f.orderIndex = read_u24(r); f.orderChannel = r.u8(); }
    if (f.split) {
        f.splitCount = r.u32();
        f.splitId = r.u16();
        f.splitIndex = r.u32();
        if (f.splitCount == 0 || f.splitCount > 8192) return false;
    }
    if (!r.has(len)) return false;
    f.payload.resize(len);
    r.read(f.payload.data(), len);
    return true;
}

// --- Datagram ---------------------------------------------------------------

inline void write_datagram_header(ByteWriter& w, uint32_t sequence) {
    w.u8(kFlagDatagram | kFlagValid);
    write_u24(w, sequence);
}

// Parse a datagram body (after the flag byte): sequence + frames.
inline bool parse_datagram_frames(const uint8_t* data, size_t size, uint32_t& seq,
                                  std::vector<Frame>& frames) {
    ByteReader r(data, size);
    seq = read_u24(r);
    while (r.has(1)) {
        Frame f;
        if (!read_frame(r, f)) return false;
        frames.push_back(std::move(f));
    }
    return true;
}

// --- ACK / NACK records ------------------------------------------------------

// Encode ACK or NACK for a set of (sorted or unsorted) sequence numbers into
// ranges. Fits within MTU by truncation-safe range emission.
inline void write_ack_records(ByteWriter& w, bool nackFlag, std::vector<uint32_t> seqs) {
    w.u8((uint8_t)(nackFlag ? kFlagNACK : kFlagACK));
    std::sort(seqs.begin(), seqs.end());
    size_t countPos = w.size();
    w.u16(0); // record count placeholder
    uint16_t records = 0;
    size_t i = 0;
    while (i < seqs.size()) {
        uint32_t first = seqs[i], last = seqs[i];
        size_t j = i + 1;
        while (j < seqs.size() && ((seqs[j] - last) & 0xFFFFFF) == 1) {
            last = seqs[j];
            ++j;
        }
        if (first == last) {
            w.u8(0x00);
            write_u24(w, first);
        } else {
            w.u8(0x01);
            write_u24(w, first);
            write_u24(w, last);
        }
        ++records;
        i = j;
    }
    // Patch the record count (little-endian u16 at the placeholder).
    w.patch_u16(countPos, records);
}

// Parse ACK/NACK records into a list of acknowledged sequence numbers.
inline bool parse_ack_records(const uint8_t* data, size_t size, bool& nackFlag,
                              std::vector<uint32_t>& seqs) {
    if (size < 3) return false;
    uint8_t flag = data[0];
    if ((flag & kFlagACK) != 0 && (flag & kFlagNACK) != 0) return false;
    nackFlag = (flag & kFlagNACK) != 0;
    ByteReader r(data + 1, size - 1);
    uint16_t records = r.u16();
    if (records > 8192) return false;
    for (uint16_t i = 0; i < records; ++i) {
        if (!r.has(1)) return false;
        uint8_t type = r.u8();
        if (type == 0x00) {
            if (!r.has(3)) return false;
            seqs.push_back(read_u24(r));
        } else if (type == 0x01) {
            if (!r.has(6)) return false;
            uint32_t first = read_u24(r);
            uint32_t last = read_u24(r);
            if (last < first || last - first > 8192) return false;
            for (uint32_t s = first; s <= last; ++s) seqs.push_back(s);
        } else {
            return false;
        }
    }
    return true;
}

} // namespace obsidian::net::raknet
