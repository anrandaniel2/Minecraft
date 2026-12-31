#include <array>

#include "test_main.hpp"
#include "obsidian/core/byte_reader.hpp"

using obsidian::ByteReader;
using obsidian::DecodeError;

OBS_TEST(varuint32_known_vectors) {
    const std::array<std::uint8_t, 2> data{0xac, 0x02};  // 300
    ByteReader r(data);
    OBS_CHECK(r.varuint32() == 300u);
    OBS_CHECK(r.empty());
}

OBS_TEST(varint32_zigzag) {
    const std::array<std::uint8_t, 4> data{0x01, 0x02, 0x03, 0x04};
    ByteReader r(data);
    OBS_CHECK(r.varint32() == -1);
    OBS_CHECK(r.varint32() == 1);
    OBS_CHECK(r.varint32() == -2);
    OBS_CHECK(r.varint32() == 2);
}

OBS_TEST(varuint32_rejects_overlong) {
    const std::array<std::uint8_t, 6> data{0x80, 0x80, 0x80, 0x80, 0x80, 0x00};
    ByteReader r(data);
    bool threw = false;
    try {
        (void)r.varuint32();
    } catch (const DecodeError&) {
        threw = true;
    }
    OBS_CHECK(threw);
}

OBS_TEST(truncated_input_throws_instead_of_reading_past_end) {
    const std::array<std::uint8_t, 3> data{0x01, 0x02, 0x03};
    ByteReader r(data);
    bool threw = false;
    try {
        (void)r.u32le();
    } catch (const DecodeError&) {
        threw = true;
    }
    OBS_CHECK(threw);
}

OBS_TEST(string_is_length_prefixed) {
    const std::array<std::uint8_t, 4> data{0x03, 'a', 'b', 'c'};
    ByteReader r(data);
    OBS_CHECK(r.string_view() == "abc");
}
