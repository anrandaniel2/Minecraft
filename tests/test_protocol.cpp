#include <array>
#include <vector>

#include "test_main.hpp"
#include "obsidian/core/byte_reader.hpp"
#include "obsidian/protocol/batch.hpp"

using namespace obsidian;
using namespace obsidian::protocol;

OBS_TEST(batch_splits_length_prefixed_packets) {
    // 0xfe, compression-none marker is absent (not negotiated), two packets.
    const std::vector<std::uint8_t> frame{0xfe, 0x02, 0xaa, 0xbb, 0x01, 0xcc};
    const auto packets = split_uncompressed_batch(frame, false);
    OBS_CHECK(packets.size() == 2);
    OBS_CHECK(packets[0].size() == 2 && packets[0][0] == 0xaa && packets[0][1] == 0xbb);
    OBS_CHECK(packets[1].size() == 1 && packets[1][0] == 0xcc);
}

OBS_TEST(batch_rejects_missing_header) {
    const std::vector<std::uint8_t> frame{0x00, 0x01, 0xaa};
    bool threw = false;
    try {
        (void)split_uncompressed_batch(frame, false);
    } catch (const DecodeError&) {
        threw = true;
    }
    OBS_CHECK(threw);
}

OBS_TEST(batch_rejects_length_past_end) {
    const std::vector<std::uint8_t> frame{0xfe, 0x09, 0xaa};
    bool threw = false;
    try {
        (void)split_uncompressed_batch(frame, false);
    } catch (const DecodeError&) {
        threw = true;
    }
    OBS_CHECK(threw);
}

OBS_TEST(packet_header_extracts_id_and_subclients) {
    // StartGame (id 11), sender 0, recipient 0.
    const std::vector<std::uint8_t> packet{0x0b, 0x55};
    std::size_t offset = 0;
    const auto h = parse_packet_header(packet, offset);
    OBS_CHECK(h.packet_id == 11);
    OBS_CHECK(h.sender_subclient == 0 && h.recipient_subclient == 0);
    OBS_CHECK(offset == 1);

    // LevelChunk id 58 with recipient subclient 2: raw = 58 | (2 << 12).
    const std::vector<std::uint8_t> p2{0xba, 0x40};  // varuint32 of 58 | 0x2000 = 8250
    std::size_t off2 = 0;
    const auto h2 = parse_packet_header(p2, off2);
    OBS_CHECK(h2.packet_id == 58);
    OBS_CHECK(h2.recipient_subclient == 2);
}
