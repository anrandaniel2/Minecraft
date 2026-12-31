#pragma once

#include "world/block.h"

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace obsidian {

constexpr std::size_t kChunkSide = 16;
constexpr std::size_t kBlocksPerSubChunk = kChunkSide * kChunkSide * kChunkSide;
constexpr std::size_t kMaxStorageLayers = 16;

struct ChunkKey {
    int dimension = 0;
    int x = 0;
    int z = 0;
    auto operator<=>(const ChunkKey&) const = default;
};

struct SubChunkKey {
    int dimension = 0;
    int x = 0;
    int y = 0;
    int z = 0;
    auto operator<=>(const SubChunkKey&) const = default;
};

class PalettedStorage {
public:
    static PalettedStorage uniform(std::uint32_t runtime_id = 0);
    static PalettedStorage from_runtime_ids(const std::array<std::uint32_t, kBlocksPerSubChunk>& values);
    static PalettedStorage from_packed(std::uint8_t bits, std::vector<std::uint32_t> words,
                                       std::vector<std::uint32_t> palette);

    std::uint32_t runtime_id(std::uint8_t x, std::uint8_t y, std::uint8_t z) const;
    std::uint32_t runtime_id_linear(std::size_t linear) const;
    bool set_runtime_id(std::uint8_t x, std::uint8_t y, std::uint8_t z, std::uint32_t runtime_id);
    bool set_runtime_id_linear(std::size_t linear, std::uint32_t runtime_id);

    std::uint8_t bits() const { return bits_; }
    bool uniform() const { return bits_ == 0; }
    const std::vector<std::uint32_t>& words() const { return words_; }
    const std::vector<std::uint32_t>& palette() const { return palette_; }
    std::size_t retained_bytes() const;
    std::vector<std::uint8_t> encode_network_payload() const;

    static std::size_t word_count(std::uint8_t bits);
    static std::uint8_t bits_for_palette(std::size_t palette_size);

private:
    std::uint8_t bits_ = 0;
    std::vector<std::uint32_t> words_;
    std::vector<std::uint32_t> palette_{0};
    std::size_t palette_index(std::size_t linear) const;
    void rebuild_from_values(const std::array<std::uint32_t, kBlocksPerSubChunk>& values);
};

class SubChunk {
public:
    SubChunk() = default;
    explicit SubChunk(int y_index) : y_index_(y_index) {}

    static SubChunk decode(const std::uint8_t* bytes, std::size_t size,
                           std::size_t* consumed = nullptr, std::string* error = nullptr);
    std::uint32_t runtime_id(std::size_t layer, std::uint8_t x, std::uint8_t y, std::uint8_t z) const;
    bool set_runtime_id(std::size_t layer, std::uint8_t x, std::uint8_t y, std::uint8_t z,
                        std::uint32_t runtime_id);
    int y_index() const { return y_index_; }
    void set_y_index(int y_index) { y_index_ = y_index; }
    std::uint8_t version() const { return version_; }
    const std::vector<PalettedStorage>& layers() const { return layers_; }
    std::vector<PalettedStorage>& layers() { return layers_; }
    std::size_t retained_bytes() const;

private:
    std::uint8_t version_ = 8;
    int y_index_ = 0;
    std::vector<PalettedStorage> layers_{PalettedStorage::uniform(0)};
};

class Chunk {
public:
    Chunk() = default;
    explicit Chunk(ChunkKey key) : key_(key) {}

    const ChunkKey& key() const { return key_; }
    std::uint32_t get_block(int x, int y, int z) const;
    bool set_block(int x, int y, int z, std::uint32_t runtime_id);
    const SubChunk* section(int y_index) const;
    SubChunk* section(int y_index);
    void put_section(const SubChunk& section);
    std::uint64_t revision() const { return revision_; }
    std::size_t retained_bytes() const;
    const std::array<std::uint8_t, 256>& biomes() const { return biomes_; }
    std::array<std::uint8_t, 256>& biomes() { return biomes_; }

private:
    ChunkKey key_;
    std::map<int, SubChunk> sections_;
    std::array<std::uint8_t, 256> biomes_{};
    std::uint64_t revision_ = 0;
};

// Decodes a LevelChunk block payload. The tail is returned separately so callers can
// decode biome, border-block and block-entity data without confusing stream boundaries.
bool decode_level_chunk(const std::uint8_t* bytes, std::size_t size, int first_subchunk_y,
                        std::size_t subchunk_count, Chunk& chunk, std::size_t* consumed,
                        std::string* error = nullptr);

int floor_div(int value, int divisor);

} // namespace obsidian
