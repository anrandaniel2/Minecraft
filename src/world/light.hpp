#pragma once
// Per-sub-chunk light channels. Each channel is either a single uniform
// nibble (allocation-free, the common case for sky-lit sections) or a
// packed 2048-byte nibble array (two 4-bit samples per byte, low nibble
// first at even linear indices). Channels collapse back to uniform when
// every sample becomes equal.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace obsidian {

inline constexpr size_t kLightSamplesPerSubChunk = 4096;
inline constexpr size_t kPackedLightBytes = kLightSamplesPerSubChunk / 2;

class LightNibbleStorage {
public:
    LightNibbleStorage() = default;
    static std::optional<LightNibbleStorage> uniform(uint8_t value) {
        if (value > 15) return std::nullopt;
        LightNibbleStorage s;
        s.uniform_value_ = value;
        s.packed_ = false;
        return s;
    }
    static LightNibbleStorage from_packed(const std::array<uint8_t, kPackedLightBytes>& bytes) {
        LightNibbleStorage s;
        uint8_t first = bytes[0] & 0x0F;
        uint8_t repeated = static_cast<uint8_t>(first | (first << 4));
        bool all_same = true;
        for (uint8_t b : bytes)
            if (b != repeated) { all_same = false; break; }
        if (all_same) {
            s.uniform_value_ = first;
            s.packed_ = false;
        } else {
            s.bytes_ = bytes;
            s.packed_ = true;
        }
        return s;
    }

    uint8_t get(size_t index) const {
        if (!packed_) return uniform_value_;
        if (index >= kLightSamplesPerSubChunk) return 0;
        uint8_t byte = bytes_[index / 2];
        return (index & 1) == 0 ? static_cast<uint8_t>(byte & 0x0F)
                                : static_cast<uint8_t>(byte >> 4);
    }
    // Returns false-without-error semantics folded into optional: nullopt
    // on out-of-range input; otherwise whether the sample changed.
    std::optional<bool> set(size_t index, uint8_t value) {
        if (value > 15 || index >= kLightSamplesPerSubChunk) return std::nullopt;
        if (get(index) == value) return false;
        if (!packed_) {
            uint8_t byte = static_cast<uint8_t>(uniform_value_ | (uniform_value_ << 4));
            bytes_.fill(byte);
            packed_ = true;
        }
        uint8_t& slot = bytes_[index / 2];
        if ((index & 1) == 0)
            slot = static_cast<uint8_t>((slot & 0xF0) | value);
        else
            slot = static_cast<uint8_t>((slot & 0x0F) | (value << 4));
        collapse_if_uniform();
        return true;
    }
    void fill(uint8_t value) {
        uniform_value_ = value > 15 ? 15 : value;
        packed_ = false;
    }
    bool is_uniform() const { return !packed_; }
    size_t allocated_bytes() const { return packed_ ? kPackedLightBytes : 0; }
    const std::array<uint8_t, kPackedLightBytes>& packed_bytes() const { return bytes_; }

private:
    void collapse_if_uniform() {
        uint8_t first = bytes_[0] & 0x0F;
        uint8_t repeated = static_cast<uint8_t>(first | (first << 4));
        for (uint8_t b : bytes_)
            if (b != repeated) return;
        uniform_value_ = first;
        packed_ = false;
    }
    bool packed_ = false;
    uint8_t uniform_value_ = 0;
    std::array<uint8_t, kPackedLightBytes> bytes_{};
};

struct SubChunkLight {
    LightNibbleStorage sky{};
    LightNibbleStorage block{};
};

} // namespace obsidian
