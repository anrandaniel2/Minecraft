// =============================================================================
// OBSIDIAN - Paletted packed storage (Bedrock subchunk block & biome format)
// -----------------------------------------------------------------------------
// Template over cell count so the SAME storage powers 16x16x16 block sections
// (COUNT=4096) and 4x4x4 biome cells (COUNT=64).
//
// Authoritative Bedrock subchunk storage layout (disk & network runtime):
//   [u8 header] = (bitsPerBlock << 1) | runtimeFlag(1)
//     bitsPerBlock == 0 -> single uniform value (no packed word array):
//       legacy: header 0x00 (always air), modern: header 0x01 + one ZigZag VarInt
//     bitsPerBlock in {1,2,3,4,5,6,8,16}
//   [N * u32 LE packed indices] where blocksPerWord = floor(32 / bitsPerBlock),
//     N = ceil(COUNT / blocksPerWord). Indices are NOT split across words:
//     block i lives at word (i / blocksPerWord), bit offset
//     (i % blocksPerWord) * bitsPerBlock, least-significant bit first.
//   [VarInt paletteLength] followed by paletteLength VarInt values
//     (legacy: unsigned VarInt; modern: ZigZag VarInt for signed hashes)
//
// Block order is XZY with Y fastest: localIndex(x,y,z) = (x<<8)|(z<<4)|y.
// =============================================================================
#pragma once

#include "engine/core/encoding/byte_stream.h"
#include "engine/core/encoding/varint.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>
#include <stdexcept>

namespace obsidian::world {

// Wire encoding of runtime palette ids.
enum class RuntimeIdEncoding : uint8_t {
    UnsignedVarInt,  // Bedrock <= 1.20 (small non-negative runtime ids)
    ZigZagVarInt,    // Bedrock >= 1.21 (signed FNV-1a block hashes & small ids)
};

template <size_t COUNT>
class PackedPalette {
public:
    static constexpr size_t kCount = COUNT;

    static constexpr uint32_t localIndex(uint32_t x, uint32_t y, uint32_t z) {
        if constexpr (COUNT == 4096) {
            return ((x & 15u) << 8) | ((z & 15u) << 4) | (y & 15u);
        } else { // 4x4x4 biome cells
            return ((x & 3u) << 4) | ((z & 3u) << 2) | (y & 3u);
        }
    }

    explicit PackedPalette(int32_t value = 0) : uniform_(value) {}

    int32_t valueAt(uint32_t idx) const {
        if (bits_ == 0) return uniform_;
        return palette_[readIndex(idx)];
    }
    int32_t valueAt(uint32_t x, uint32_t y, uint32_t z) const {
        return valueAt(localIndex(x, y, z));
    }

    void set(uint32_t idx, int32_t value) {
        if (bits_ == 0) {
            if (uniform_ == value) return;
            // Promote uniform to a 1-bit storage with palette [old, value] if
            // an index maps to old, or just [value] then set idx.
            uint8_t b = 1;
            std::vector<uint32_t> words(words_for_bits(b), 0u);
            std::vector<int32_t> pal{uniform_};
            std::swap(bits_, b);
            std::swap(data_, words);
            std::swap(palette_, pal);
        }
        uint32_t pi = intern(value);
        writeIndex(idx, pi);
    }
    void set(uint32_t x, uint32_t y, uint32_t z, int32_t value) {
        set(localIndex(x, y, z), value);
    }

    uint8_t bits_per_block() const { return bits_; }
    size_t palette_size() const { return bits_ == 0 ? 1 : palette_.size(); }
    const std::vector<int32_t>& palette() const { return palette_; }
    bool is_uniform() const { return bits_ == 0; }
    int32_t uniform_value() const { return uniform_; }
    size_t data_words() const { return data_.size(); }

    void expand(std::vector<uint32_t>& out) const {
        out.resize(COUNT);
        for (uint32_t i = 0; i < COUNT; ++i) out[i] = (uint32_t)valueAt(i);
    }

    void serialize(encoding::ByteWriter& w,
                   RuntimeIdEncoding mode = RuntimeIdEncoding::ZigZagVarInt) const {
        if (bits_ == 0) {
            if (mode == RuntimeIdEncoding::UnsignedVarInt) {
                w.u8(0); // legacy uniform air
            } else {
                w.u8(1); // modern uniform with explicit value
                encoding::write_varint32(w, uniform_);
            }
            return;
        }
        w.u8((uint8_t)((bits_ << 1) | 1u));
        for (uint32_t word : data_) w.u32(word);
        encoding::write_varuint32(w, (uint32_t)palette_.size());
        for (int32_t v : palette_) {
            if (mode == RuntimeIdEncoding::ZigZagVarInt)
                encoding::write_varint32(w, v);
            else
                encoding::write_varuint32(w, (uint32_t)v);
        }
    }

    static PackedPalette deserialize(encoding::ByteReader& r,
                                     RuntimeIdEncoding mode = RuntimeIdEncoding::ZigZagVarInt) {
        PackedPalette p;
        uint8_t header = r.u8();
        if ((header & 1u) == 0)
            throw std::runtime_error("PackedPalette: expected runtime palette");
        uint8_t bits = (uint8_t)(header >> 1);
        if (bits == 0) {
            if (mode == RuntimeIdEncoding::ZigZagVarInt) {
                p.uniform_ = encoding::read_varint32(r);
            } else {
                p.uniform_ = 0;
            }
            return p;
        }
        if (!valid_bits(bits))
            throw std::runtime_error("PackedPalette: invalid bitsPerBlock");
        size_t words = words_for_bits(bits);
        p.data_.resize(words);
        for (size_t i = 0; i < words; ++i) p.data_[i] = r.u32();
        uint32_t len = encoding::read_varuint32(r);
        if (len == 0 || len > 65536)
            throw std::runtime_error("PackedPalette: invalid palette length");
        p.palette_.resize(len);
        for (uint32_t i = 0; i < len; ++i) {
            p.palette_[i] = (mode == RuntimeIdEncoding::ZigZagVarInt)
                ? encoding::read_varint32(r)
                : (int32_t)encoding::read_varuint32(r);
        }
        p.bits_ = bits;
        return p;
    }

    void clear(int32_t value = 0) {
        bits_ = 0; uniform_ = value; data_.clear(); palette_.clear();
    }

private:
    static constexpr uint8_t kBitsChoices[] = {1, 2, 3, 4, 5, 6, 8, 16};
    static bool valid_bits(uint8_t b) {
        for (uint8_t c : kBitsChoices) if (c == b) return true;
        return false;
    }
    static uint32_t blocks_per_word(uint8_t bits) { return 32u / bits; }
    static size_t words_for_bits(uint8_t bits) {
        return (COUNT + blocks_per_word(bits) - 1) / blocks_per_word(bits);
    }
    static uint32_t mask_for(uint8_t bits) { return (1u << bits) - 1u; }

    uint32_t readIndex(uint32_t i) const {
        uint32_t bpw = blocks_per_word(bits_);
        uint32_t word = i / bpw;
        uint32_t shift = (i % bpw) * bits_;
        return (data_[word] >> shift) & mask_for(bits_);
    }
    void writeIndex(uint32_t i, uint32_t pi) {
        uint32_t bpw = blocks_per_word(bits_);
        uint32_t word = i / bpw;
        uint32_t shift = (i % bpw) * bits_;
        uint32_t m = mask_for(bits_);
        data_[word] &= ~(m << shift);
        data_[word] |= (pi & m) << shift;
    }

    uint32_t intern(int32_t value) {
        for (uint32_t i = 0; i < palette_.size(); ++i)
            if (palette_[i] == value) return i;
        if (bits_ == 0 || palette_.size() + 1 > (size_t)(1u << bits_)) grow();
        palette_.push_back(value);
        return (uint32_t)(palette_.size() - 1);
    }

    void grow() {
        uint8_t newBits = bits_;
        for (uint8_t c : kBitsChoices) {
            if (c > bits_ && (palette_.size() + 1 <= (size_t)(1u << c))) {
                newBits = c; break;
            }
        }
        if (newBits == bits_) {
            // Max width reached; palette limit exceeded.
            throw std::runtime_error("PackedPalette: palette exceeds 65536 entries");
        }
        std::vector<uint32_t> old = std::move(data_);
        uint8_t oldBits = bits_;
        data_ = std::vector<uint32_t>(words_for_bits(newBits), 0u);
        bits_ = newBits;
        if (oldBits == 0) return; // all existing cells map to palette index 0
        uint32_t oldBpw = blocks_per_word(oldBits);
        uint32_t mask = mask_for(oldBits);
        for (uint32_t i = 0; i < COUNT; ++i) {
            uint32_t pi = (old[i / oldBpw] >> ((i % oldBpw) * oldBits)) & mask;
            writeIndex(i, pi);
        }
    }

    uint8_t bits_ = 0;
    int32_t uniform_ = 0;
    std::vector<int32_t> palette_;
    std::vector<uint32_t> data_;
};

using BlockStorage = PackedPalette<4096>;   // 16x16x16 section
using BiomeStorage = PackedPalette<64>;     // 4x4x4 biome cells

} // namespace obsidian::world
