#include "obsidian/world/subchunk.hpp"

#include <cstring>

namespace obsidian::world {

namespace {

constexpr bool supported_bits(std::uint8_t bits) noexcept {
    return bits == 0 || bits == 1 || bits == 2 || bits == 3 || bits == 4 || bits == 5 ||
           bits == 6 || bits == 8 || bits == 16;
}

}  // namespace

std::uint32_t PalettedLayer::runtime_id(int x, int y, int z) const noexcept {
    if (bits_ == 0) {
        return palette_.empty() ? 0u : palette_.front();
    }
    const std::size_t i = static_cast<std::size_t>(linear_index(x, y, z));
    const std::size_t per = indices_per_word(bits_);
    const std::uint32_t word = words_[i / per];
    const std::uint32_t mask = (1u << bits_) - 1u;
    const std::uint32_t index = (word >> ((i % per) * bits_)) & mask;
    return palette_[index];
}

void PalettedLayer::expand(std::span<std::uint32_t, kBlocksPerSubChunk> out) const noexcept {
    if (bits_ == 0) {
        const std::uint32_t id = palette_.empty() ? 0u : palette_.front();
        for (auto& v : out) {
            v = id;
        }
        return;
    }
    const std::size_t per = indices_per_word(bits_);
    const std::uint32_t mask = (1u << bits_) - 1u;
    for (std::size_t i = 0; i < kBlocksPerSubChunk; ++i) {
        const std::uint32_t word = words_[i / per];
        const std::uint32_t index = (word >> ((i % per) * bits_)) & mask;
        out[i] = palette_[index];
    }
}

PalettedLayer PalettedLayer::decode_network(ByteReader& reader) {
    const std::uint8_t flags = reader.u8();
    const bool runtime_ids = (flags & 1) != 0;
    const std::uint8_t bits = static_cast<std::uint8_t>(flags >> 1);
    if (!supported_bits(bits)) {
        throw DecodeError("unsupported palette index width");
    }
    if (!runtime_ids) {
        // Non-network storage carries NBT block states; the block registry path is not
        // implemented yet, so refuse rather than guess.
        throw DecodeError("non-network (NBT) palettes are not supported yet");
    }

    PalettedLayer layer;
    layer.bits_ = bits;
    const std::size_t words = word_count(bits);
    layer.words_.resize(words);
    for (std::size_t w = 0; w < words; ++w) {
        layer.words_[w] = reader.u32le();
    }

    const std::int32_t palette_size = reader.varint32();
    if (palette_size <= 0) {
        throw DecodeError("empty palette");
    }
    const std::size_t capacity = std::size_t{1} << (bits == 0 ? 0 : bits);
    if (bits != 0 && static_cast<std::size_t>(palette_size) > capacity) {
        throw DecodeError("palette larger than index width allows");
    }
    if (static_cast<std::size_t>(palette_size) > kBlocksPerSubChunk) {
        throw DecodeError("palette larger than a sub-chunk");
    }
    layer.palette_.reserve(static_cast<std::size_t>(palette_size));
    for (std::int32_t i = 0; i < palette_size; ++i) {
        layer.palette_.push_back(static_cast<std::uint32_t>(reader.varint32()));
    }

    if (bits != 0) {
        // Every stored index must reference a palette entry.
        const std::size_t per = indices_per_word(bits);
        const std::uint32_t mask = (1u << bits) - 1u;
        for (std::size_t i = 0; i < kBlocksPerSubChunk; ++i) {
            const std::uint32_t index = (layer.words_[i / per] >> ((i % per) * bits)) & mask;
            if (index >= layer.palette_.size()) {
                throw DecodeError("palette index out of range");
            }
        }
    }
    return layer;
}

SubChunk SubChunk::decode(std::span<const std::uint8_t> payload) {
    ByteReader reader(payload);
    SubChunk sub;
    sub.version_ = reader.u8();
    std::uint8_t layer_count = 1;
    if (sub.version_ == 8 || sub.version_ == 9) {
        layer_count = reader.u8();
        if (layer_count == 0 || layer_count > 2) {
            throw DecodeError("unsupported sub-chunk layer count");
        }
    } else {
        throw DecodeError("unsupported sub-chunk version");
    }
    if (sub.version_ == 9) {
        sub.y_index_ = static_cast<std::int8_t>(reader.u8());
    }
    sub.layers_.reserve(layer_count);
    for (std::uint8_t i = 0; i < layer_count; ++i) {
        sub.layers_.push_back(PalettedLayer::decode_network(reader));
    }
    return sub;
}

}  // namespace obsidian::world
