// Bedrock SubChunk decoding: 16x16x16 paletted block storage.
//
// Each layer is stored as packed palette indices plus a palette of runtime block IDs.
// Indices are packed into little-endian 32-bit words without spanning word boundaries:
// a word holds 32 / bits indices. Block order inside a layer is x << 8 | z << 4 | y.
// Layer 0 is the primary block layer; layer 1 carries waterlogging.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "obsidian/core/byte_reader.hpp"

namespace obsidian::world {

inline constexpr int kSubChunkSize = 16;
inline constexpr int kBlocksPerSubChunk = kSubChunkSize * kSubChunkSize * kSubChunkSize;

class PalettedLayer {
public:
    // Index width in bits; 0 means a single-entry palette with no index words.
    [[nodiscard]] std::uint8_t bits() const noexcept { return bits_; }
    [[nodiscard]] const std::vector<std::uint32_t>& palette() const noexcept { return palette_; }

    // Runtime block ID at local coordinates (each 0..15).
    [[nodiscard]] std::uint32_t runtime_id(int x, int y, int z) const noexcept;

    // Expands the layer into 4096 runtime IDs in canonical order. Used by meshing once per
    // decode, not per block access.
    void expand(std::span<std::uint32_t, kBlocksPerSubChunk> out) const noexcept;

    static PalettedLayer decode_network(ByteReader& reader);

private:
    friend class SubChunk;
    std::uint8_t bits_ = 0;
    std::vector<std::uint32_t> words_;
    std::vector<std::uint32_t> palette_;
};

class SubChunk {
public:
    // Decodes a SubChunk payload (version 8 or 9) with network runtime IDs.
    // Throws obsidian::DecodeError on malformed or unsupported data.
    static SubChunk decode(std::span<const std::uint8_t> payload);

    [[nodiscard]] std::uint8_t version() const noexcept { return version_; }
    [[nodiscard]] std::int8_t y_index() const noexcept { return y_index_; }
    [[nodiscard]] const std::vector<PalettedLayer>& layers() const noexcept { return layers_; }

    [[nodiscard]] std::uint32_t runtime_id(int x, int y, int z, int layer = 0) const noexcept {
        return layers_[static_cast<std::size_t>(layer)].runtime_id(x, y, z);
    }

private:
    std::uint8_t version_ = 0;
    std::int8_t y_index_ = 0;
    std::vector<PalettedLayer> layers_;
};

// Packing helpers exposed for tests and for the mesher's fast paths.
[[nodiscard]] constexpr std::size_t indices_per_word(std::uint8_t bits) noexcept {
    return bits == 0 ? 0 : 32u / bits;
}

[[nodiscard]] constexpr std::size_t word_count(std::uint8_t bits) noexcept {
    const std::size_t per = indices_per_word(bits);
    return per == 0 ? 0 : (kBlocksPerSubChunk + per - 1) / per;
}

[[nodiscard]] constexpr int linear_index(int x, int y, int z) noexcept {
    return (x << 8) | (z << 4) | y;
}

}  // namespace obsidian::world
