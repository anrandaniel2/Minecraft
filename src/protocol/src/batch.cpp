#include "obsidian/protocol/batch.hpp"

#include "obsidian/core/byte_reader.hpp"

namespace obsidian::protocol {

std::vector<std::span<const std::uint8_t>> split_batch_body(std::span<const std::uint8_t> body) {
    std::vector<std::span<const std::uint8_t>> packets;
    ByteReader reader(body);
    while (!reader.empty()) {
        if (packets.size() >= kMaxPacketsPerBatch) {
            throw DecodeError("batch exceeds packet limit");
        }
        const std::uint32_t length = reader.varuint32();
        if (length == 0 || length > reader.remaining()) {
            throw DecodeError("packet length out of range");
        }
        packets.push_back(reader.bytes(length));
    }
    return packets;
}

std::vector<std::span<const std::uint8_t>> split_uncompressed_batch(
    std::span<const std::uint8_t> frame, bool compression_negotiated) {
    ByteReader reader(frame);
    if (reader.u8() != kBatchHeader) {
        throw DecodeError("missing 0xfe batch header");
    }
    if (compression_negotiated) {
        // The algorithm byte is consumed here; this helper only accepts the uncompressed marker.
        if (reader.u8() != kCompressionNone) {
            throw DecodeError("compressed batch passed to uncompressed splitter");
        }
    }
    return split_batch_body(std::span<const std::uint8_t>(frame.data() + reader.position(),
                                                          reader.remaining()));
}

PacketHeader parse_packet_header(std::span<const std::uint8_t> packet, std::size_t& body_offset) {
    ByteReader reader(packet);
    const std::uint32_t raw = reader.varuint32();
    PacketHeader header;
    header.packet_id = raw & 0x3ff;
    header.sender_subclient = static_cast<std::uint8_t>((raw >> 10) & 0x3);
    header.recipient_subclient = static_cast<std::uint8_t>((raw >> 12) & 0x3);
    body_offset = reader.position();
    return header;
}

}  // namespace obsidian::protocol
