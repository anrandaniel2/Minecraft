#include "palette.hpp"

#include <algorithm>

namespace obsidian {

PalettedStorage PalettedStorage::from_runtime_ids(
    const std::array<uint32_t, kBlocksPerSubChunk>& cells) {
    std::vector<uint32_t> palette;
    palette.reserve(16);
    std::vector<size_t> indices(kBlocksPerSubChunk);
    for (size_t i = 0; i < kBlocksPerSubChunk; ++i) {
        uint32_t v = cells[i];
        auto it = std::find(palette.begin(), palette.end(), v);
        if (it == palette.end()) {
            indices[i] = palette.size();
            palette.push_back(v);
        } else {
            indices[i] = static_cast<size_t>(it - palette.begin());
        }
    }
    PalettedStorage s;
    s.repack_with_palette(palette, indices);
    return s;
}

PalettedStorage PalettedStorage::from_packed(uint8_t bits, std::vector<uint32_t> words,
                                             std::vector<uint32_t> palette) {
    PalettedStorage s;
    s.bits_ = bits;
    size_t max_len = std::min<size_t>(size_t{1} << bits, kBlocksPerSubChunk);
    if (palette.empty()) palette.push_back(0);
    if (palette.size() > max_len) palette.resize(max_len);
    words.resize(word_count_for_bits(bits), 0);
    s.words_ = std::move(words);
    s.palette_ = std::move(palette);
    // Vanilla rewrites out-of-range indices to palette entry zero.
    if (s.bits_ != 0 && s.palette_.size() < (size_t{1} << s.bits_)) {
        size_t per_word = cells_per_word(s.bits_);
        uint32_t mask = (1u << s.bits_) - 1;
        size_t limit = s.palette_.size();
        for (size_t wi = 0; wi < s.words_.size(); ++wi) {
            uint32_t word = s.words_[wi];
            uint32_t fixed = word;
            for (size_t slot = 0; slot < per_word; ++slot) {
                size_t linear = wi * per_word + slot;
                if (linear >= kBlocksPerSubChunk) break;
                uint32_t idx = (word >> (slot * s.bits_)) & mask;
                if (idx >= limit) {
                    uint32_t shift = static_cast<uint32_t>(slot * s.bits_);
                    fixed &= ~(mask << shift);
                }
            }
            s.words_[wi] = fixed;
        }
    }
    return s;
}

PalettedStorage PalettedStorage::from_columns(const std::array<uint32_t, 256>& columns) {
    std::array<uint32_t, kBlocksPerSubChunk> cells{};
    for (size_t x = 0; x < 16; ++x)
        for (size_t z = 0; z < 16; ++z)
            for (size_t y = 0; y < 16; ++y)
                cells[linear_index(static_cast<uint8_t>(x), static_cast<uint8_t>(y),
                                   static_cast<uint8_t>(z))] =
                    columns[x * 16 + z];
    return from_runtime_ids(cells);
}

size_t PalettedStorage::palette_index_at(size_t linear) const {
    if (bits_ == 0) return 0;
    size_t per_word = cells_per_word(bits_);
    size_t word = linear / per_word;
    size_t slot = linear % per_word;
    if (word >= words_.size()) return 0;
    uint32_t mask = (1u << bits_) - 1;
    return (words_[word] >> (slot * bits_)) & mask;
}

uint32_t PalettedStorage::palette_index_or_zero(size_t linear) const {
    size_t idx = palette_index_at(linear);
    return idx < palette_.size() ? static_cast<uint32_t>(idx) : 0u;
}

int PalettedStorage::find_in_palette(uint32_t value) const {
    for (size_t i = 0; i < palette_.size(); ++i)
        if (palette_[i] == value) return static_cast<int>(i);
    return -1;
}

void PalettedStorage::repack_with_palette(const std::vector<uint32_t>& new_palette,
                                          const std::vector<size_t>& new_indices) {
    palette_ = new_palette;
    if (palette_.empty()) palette_.push_back(0);
    bits_ = bits_for_palette_len(palette_.size());
    words_.assign(word_count_for_bits(bits_), 0);
    if (bits_ != 0) {
        size_t per_word = cells_per_word(bits_);
        for (size_t i = 0; i < kBlocksPerSubChunk; ++i) {
            size_t word = i / per_word;
            size_t slot = i % per_word;
            words_[word] |= static_cast<uint32_t>(new_indices[i]) << (slot * bits_);
        }
    }
}

bool PalettedStorage::set_at(size_t linear, uint32_t value) {
    if (runtime_id_at(linear) == value) return false;
    int existing = find_in_palette(value);
    std::vector<uint32_t> new_palette = palette_;
    size_t new_index = 0;
    if (existing >= 0) {
        new_index = static_cast<size_t>(existing);
    } else {
        new_index = new_palette.size();
        new_palette.push_back(value);
    }
    uint8_t required = bits_for_palette_len(new_palette.size());
    if (required == bits_ && bits_ != 0) {
        // Same width: patch the single slot in place.
        size_t per_word = cells_per_word(bits_);
        size_t word = linear / per_word;
        size_t slot = linear % per_word;
        uint32_t mask = ((1u << bits_) - 1) << (slot * bits_);
        words_[word] = (words_[word] & ~mask) |
                       ((static_cast<uint32_t>(new_index) << (slot * bits_)) & mask);
        palette_ = std::move(new_palette);
        return true;
    }
    // Widen (or leave uniform): rebuild indices under the new palette.
    std::vector<size_t> indices(kBlocksPerSubChunk);
    for (size_t i = 0; i < kBlocksPerSubChunk; ++i) {
        if (i == linear) {
            indices[i] = new_index;
        } else {
            uint32_t old_value = runtime_id_at(i);
            int pos = -1;
            if (existing >= 0) {
                // Old palette is a prefix of the new one.
                pos = find_in_palette(old_value);
            } else {
                // Values keep their old palette positions (prefix + append).
                for (size_t p = 0; p < palette_.size() && p < new_palette.size(); ++p) {
                    if (new_palette[p] == old_value) { pos = static_cast<int>(p); break; }
                }
            }
            indices[i] = pos >= 0 ? static_cast<size_t>(pos) : 0;
        }
    }
    repack_with_palette(new_palette, indices);
    return true;
}

bool PalettedStorage::contains_only(uint32_t value) const {
    if (bits_ == 0) return palette_[0] == value;
    for (size_t i = 0; i < kBlocksPerSubChunk; ++i)
        if (runtime_id_at(i) != value) return false;
    return true;
}

bool PalettedStorage::contains(uint32_t value) const {
    int idx = find_in_palette(value);
    if (idx < 0) return false;
    if (bits_ == 0) return true;
    size_t per_word = cells_per_word(bits_);
    uint32_t mask = (1u << bits_) - 1;
    for (size_t wi = 0; wi < words_.size(); ++wi) {
        size_t slots = std::min(per_word, kBlocksPerSubChunk - wi * per_word);
        for (size_t slot = 0; slot < slots; ++slot) {
            if (((words_[wi] >> (slot * bits_)) & mask) == static_cast<uint32_t>(idx))
                return true;
        }
    }
    return false;
}

} // namespace obsidian
