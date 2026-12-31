#include <cstdint>
#include <vector>

#include "test_main.hpp"
#include "obsidian/world/subchunk.hpp"

using namespace obsidian;
using namespace obsidian::world;

namespace {

void put_varint32(std::vector<std::uint8_t>& out, std::int32_t value) {
    std::uint32_t u = (static_cast<std::uint32_t>(value) << 1) ^
                      static_cast<std::uint32_t>(value >> 31);
    while (u >= 0x80) {
        out.push_back(static_cast<std::uint8_t>(u | 0x80));
        u >>= 7;
    }
    out.push_back(static_cast<std::uint8_t>(u));
}

// Builds a v9 sub-chunk with one network layer. `index_of(i)` gives the palette index of linear
// block i, where i = x<<8 | z<<4 | y.
template <typename IndexFn>
std::vector<std::uint8_t> build_v9(std::uint8_t bits, const std::vector<std::uint32_t>& palette,
                                   IndexFn index_of, std::uint8_t y_index) {
    std::vector<std::uint8_t> out{9, 1, y_index};
    out.push_back(static_cast<std::uint8_t>((bits << 1) | 1));  // network runtime IDs
    if (bits != 0) {
        const std::size_t per = 32u / bits;
        const std::size_t words = (kBlocksPerSubChunk + per - 1) / per;
        std::vector<std::uint32_t> w(words, 0);
        for (std::size_t i = 0; i < kBlocksPerSubChunk; ++i) {
            w[i / per] |= static_cast<std::uint32_t>(index_of(i)) << ((i % per) * bits);
        }
        for (std::uint32_t v : w) {
            for (int b = 0; b < 4; ++b) {
                out.push_back(static_cast<std::uint8_t>(v >> (8 * b)));
            }
        }
    }
    put_varint32(out, static_cast<std::int32_t>(palette.size()));
    for (std::uint32_t id : palette) {
        put_varint32(out, static_cast<std::int32_t>(id));
    }
    return out;
}

}  // namespace

OBS_TEST(subchunk_v9_four_bit_palette_round_trip) {
    // Palette: air(0), stone(7), a state id 1000. Index pattern depends on position.
    const std::vector<std::uint32_t> palette{0, 7, 1000};
    auto index_of = [](std::size_t i) -> std::uint32_t {
        return static_cast<std::uint32_t>((i * 7 + 3) % 3);
    };
    const auto payload = build_v9(4, palette, index_of, 5);
    const SubChunk sub = SubChunk::decode(payload);

    OBS_CHECK(sub.version() == 9);
    OBS_CHECK(sub.y_index() == 5);
    OBS_CHECK(sub.layers().size() == 1);
    OBS_CHECK(sub.layers()[0].bits() == 4);

    for (int x = 0; x < 16; ++x) {
        for (int y = 0; y < 16; ++y) {
            for (int z = 0; z < 16; ++z) {
                const std::size_t i = static_cast<std::size_t>(linear_index(x, y, z));
                OBS_CHECK(sub.runtime_id(x, y, z) == palette[index_of(i)]);
            }
        }
    }

    std::array<std::uint32_t, kBlocksPerSubChunk> flat{};
    sub.layers()[0].expand(flat);
    for (int x = 0; x < 16; ++x) {
        for (int y = 0; y < 16; ++y) {
            for (int z = 0; z < 16; ++z) {
                OBS_CHECK(flat[static_cast<std::size_t>(linear_index(x, y, z))] ==
                          sub.runtime_id(x, y, z));
            }
        }
    }
}

OBS_TEST(subchunk_three_bit_packing_does_not_span_words) {
    // 3-bit indices pack 10 per word; check the boundary block explicitly.
    const std::vector<std::uint32_t> palette{1, 2, 3, 4, 5};
    auto index_of = [](std::size_t i) -> std::uint32_t { return static_cast<std::uint32_t>(i % 5); };
    const SubChunk sub = SubChunk::decode(build_v9(3, palette, index_of, 0));
    OBS_CHECK(sub.layers()[0].bits() == 3);
    for (std::size_t i = 0; i < kBlocksPerSubChunk; ++i) {
        const int x = static_cast<int>(i >> 8);
        const int z = static_cast<int>((i >> 4) & 0xf);
        const int y = static_cast<int>(i & 0xf);
        OBS_CHECK(sub.runtime_id(x, y, z) == palette[i % 5]);
    }
}

OBS_TEST(subchunk_zero_bit_single_palette_is_uniform) {
    const std::vector<std::uint32_t> palette{42};
    auto index_of = [](std::size_t) -> std::uint32_t { return 0; };
    const SubChunk sub = SubChunk::decode(build_v9(0, palette, index_of, 0));
    OBS_CHECK(sub.layers()[0].bits() == 0);
    OBS_CHECK(sub.runtime_id(0, 0, 0) == 42);
    OBS_CHECK(sub.runtime_id(15, 15, 15) == 42);
}

OBS_TEST(subchunk_rejects_out_of_range_palette_index) {
    // Palette of 2 entries but indices written as 3 for some blocks.
    const std::vector<std::uint32_t> palette{1, 2};
    auto index_of = [](std::size_t i) -> std::uint32_t { return i == 100 ? 3u : 0u; };
    const auto payload = build_v9(2, palette, index_of, 0);
    bool threw = false;
    try {
        (void)SubChunk::decode(payload);
    } catch (const DecodeError&) {
        threw = true;
    }
    OBS_CHECK(threw);
}

OBS_TEST(subchunk_rejects_unsupported_version) {
    const std::vector<std::uint8_t> payload{7, 1};
    bool threw = false;
    try {
        (void)SubChunk::decode(payload);
    } catch (const DecodeError&) {
        threw = true;
    }
    OBS_CHECK(threw);
}
