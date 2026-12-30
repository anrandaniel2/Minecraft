#pragma once
// Palette-native block storage for one 16x16x16 sub-chunk layer.
//
// Bedrock wire layout reproduced exactly (verified against the reference):
//   * linear cell order is X, then Z, then Y: index = (x<<8)|(z<<4)|y
//   * supported widths: 0 (uniform), 1, 2, 3, 4, 5, 6, 8, 16 bits
//   * cells are packed into 32-bit words with per-word padding:
//     each word holds floor(32/bits) cells and never straddles, giving
//     word counts [0,128,256,410,512,683,820,1024,2048].
// A decoded layer therefore stays palette+packed-words at runtime; it is
// never expanded into a flat per-block object array.
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace obsidian {

inline constexpr size_t kSubChunkSide = 16;
inline constexpr size_t kBlocksPerSubChunk = 4096;
inline constexpr std::array<uint8_t, 9> kSupportedBits = {0, 1, 2, 3, 4, 5, 6, 8, 16};
inline constexpr std::array<uint8_t, 8> kPackedBits = {1, 2, 3, 4, 5, 6, 8, 16};

inline constexpr size_t linear_index(uint8_t x, uint8_t y, uint8_t z) {
    return (static_cast<size_t>(x) << 8) | (static_cast<size_t>(z) << 4) |
           static_cast<size_t>(y);
}
inline constexpr size_t cells_per_word(uint8_t bits) {
    return bits == 0 ? 4096u : (32u / bits);
}
inline constexpr size_t word_count_for_bits(uint8_t bits) {
    if (bits == 0) return 0;
    size_t per_word = 32u / bits;
    return (kBlocksPerSubChunk - 1) / per_word + 1;
}
inline constexpr uint8_t bits_for_palette_len(size_t palette_len) {
    if (palette_len <= 1) return 0;
    for (uint8_t bits : kSupportedBits) {
        if (bits == 0) continue;
        if (palette_len <= (size_t{1} << bits)) return bits;
    }
    return 16;
}
inline constexpr bool is_packed_bits(uint8_t bits) {
    for (uint8_t b : kPackedBits)
        if (b == bits) return true;
    return false;
}

class PalettedStorage {
public:
    PalettedStorage() = default;

    static PalettedStorage uniform(uint32_t value) {
        PalettedStorage s;
        s.bits_ = 0;
        s.palette_ = {value};
        return s;
    }
    // Builds from resolved runtime ids in linear (XZY) order. Palette
    // order is first-seen in linear order.
    static PalettedStorage from_runtime_ids(const std::array<uint32_t, kBlocksPerSubChunk>& cells);

    // Raw wire construction. Palette length is clamped to capacity and
    // indices at/above the palette length are rewritten to entry zero,
    // exactly as vanilla does with malformed payloads.
    static PalettedStorage from_packed(uint8_t bits, std::vector<uint32_t> words,
                                       std::vector<uint32_t> palette);

    // Column-extruded build (biomes): columns[x*16+z] repeated over Y.
    static PalettedStorage from_columns(const std::array<uint32_t, 256>& columns);

    uint8_t bits_per_index() const { return bits_; }
    const std::vector<uint32_t>& words() const { return words_; }
    const std::vector<uint32_t>& palette() const { return palette_; }
    size_t palette_size() const { return palette_.size(); }
    bool is_uniform() const { return bits_ == 0; }

    size_t palette_index_at(size_t linear) const;
    uint32_t runtime_id_at(size_t linear) const {
        size_t idx = palette_index_at(linear);
        return idx < palette_.size() ? palette_[idx] : 0;
    }
    uint32_t runtime_id(uint8_t x, uint8_t y, uint8_t z) const {
        return runtime_id_at(linear_index(x, y, z));
    }

    // Sets one cell. Returns true when the stored value changed. New
    // palette values are appended (existing palette order is preserved)
    // and the packing widens when the palette outgrows the width.
    bool set_at(size_t linear, uint32_t value);

    bool contains_only(uint32_t value) const;
    bool contains(uint32_t value) const;
    size_t retained_heap_bytes() const { return words_.size() * 4 + palette_.size() * 4; }

    bool operator==(const PalettedStorage& o) const {
        return bits_ == o.bits_ && words_ == o.words_ && palette_ == o.palette_;
    }
    bool operator!=(const PalettedStorage& o) const { return !(*this == o); }

private:
    uint32_t palette_index_or_zero(size_t linear) const;
    int find_in_palette(uint32_t value) const;
    void repack_with_palette(const std::vector<uint32_t>& new_palette,
                             const std::vector<size_t>& new_indices);
    uint8_t bits_ = 0;
    std::vector<uint32_t> words_;
    std::vector<uint32_t> palette_{0};
};

} // namespace obsidian
