// Bedrock packet batch framing (the "0xfe" game-packet wrapper).
//
// Wire layout of one batch, after the transport (RakNet) delivers it:
//   0xfe                       batch header
//   [compression algorithm]    1 byte, present once NetworkSettings is negotiated
//                              (0x00 = Flate, 0x01 = Snappy, 0xff = none)
//   payload                    concatenated [varuint32 length][packet bytes]...
//
// Encryption (AES-256-CTR with an 8-byte keyed checksum) and decompression are
// applied by the transport layer before this framing is parsed; see docs/PROTOCOL.md.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace obsidian::protocol {

inline constexpr std::uint8_t kBatchHeader = 0xfe;
inline constexpr std::uint8_t kCompressionFlate = 0x00;
inline constexpr std::uint8_t kCompressionSnappy = 0x01;
inline constexpr std::uint8_t kCompressionNone = 0xff;

// Maximum packets accepted in one batch. Matches the limit enforced by reference
// implementations and bounds allocation on hostile input.
inline constexpr std::size_t kMaxPacketsPerBatch = 812;

// Splits an already decompressed batch body into individual packet payloads.
// Returned spans point into `body` and are only valid while it lives.
std::vector<std::span<const std::uint8_t>> split_batch_body(std::span<const std::uint8_t> body);

// Parses a full batch frame whose compression is `compression_byte` (or kCompressionNone).
// Only the uncompressed case is handled here; compressed bodies must be inflated by the caller
// and passed to split_batch_body.
std::vector<std::span<const std::uint8_t>> split_uncompressed_batch(
    std::span<const std::uint8_t> frame, bool compression_negotiated);

// Packet header: varuint32 = packet_id | sender_subclient << 10 | recipient_subclient << 12.
struct PacketHeader {
    std::uint32_t packet_id = 0;
    std::uint8_t sender_subclient = 0;
    std::uint8_t recipient_subclient = 0;
};

PacketHeader parse_packet_header(std::span<const std::uint8_t> packet, std::size_t& body_offset);

}  // namespace obsidian::protocol
