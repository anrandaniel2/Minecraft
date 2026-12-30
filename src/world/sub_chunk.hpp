#pragma once
// One decoded 16x16x16 Bedrock sub-chunk (up to two wire layers: base
// blocks and waterlogged layer).
//
// Wire versions handled (reference behaviour):
//   * 0, 2..7  legacy: 4096 id bytes + 2048 data nibbles skipped; the
//              layer reads back as air (provisional legacy mapping).
//   * 8        storage count byte present (capped at 2 readable layers).
//   * 9        v8 plus an embedded absolute Y index byte.
//   * >9       layers are treated as uniform air without consuming
//              payload [[gap]] -- see docs/CINNABAR_REFERENCE.md.
// Storage header: bit0 = runtime palette (1) vs persistent NBT (0),
// remaining bits are the width; 0 and 0x7f mean a single-entry uniform
// palette. Packed widths are 1,2,3,4,5,6,8,16; anything else is uniform
// air and consumes no palette entries. Malformed input never fails:
// reads past the end yield zero.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "palette.hpp"
#include "nbt_reader.hpp"

namespace obsidian {

// Resolves raw wire values to canonical registry ids.
struct BlockIdsResolver {
    uint32_t air = 0;
    std::function<uint32_t(uint32_t network_id)> resolve_network = [](uint32_t id) { return id; };
    // Persistent entries: receives the parsed NBT compound (name/states).
    std::function<uint32_t(const NbtValue&)> resolve_persistent = [](const NbtValue&) { return 0; };
};

// Bounds-tolerant byte reader with vanilla stream semantics.
class WireReader {
public:
    WireReader(const uint8_t* data, size_t size) : data_(data), size_(size) {}
    explicit WireReader(const std::vector<uint8_t>& bytes) : WireReader(bytes.data(), bytes.size()) {}

    uint8_t read_u8() {
        if (pos_ >= size_) { failed_ = true; return 0; }
        return data_[pos_++];
    }
    // Returns false and parks at the end when fewer than count bytes remain.
    bool read_exact(size_t count, const uint8_t*& out) {
        if (pos_ + count > size_) { failed_ = true; pos_ = size_; return false; }
        out = data_ + pos_;
        pos_ += count;
        return true;
    }
    void skip(size_t count) {
        if (pos_ + count > size_) { failed_ = true; pos_ = size_; return; }
        pos_ += count;
    }
    void skip_to_end() { pos_ = size_; }
    // Zigzag VarInt32; unterminated 5th byte or EOF yields 0.
    int32_t read_var_i32() {
        uint32_t encoded = 0;
        for (int i = 0; i < 5; ++i) {
            if (pos_ >= size_) { failed_ = true; return 0; }
            uint8_t byte = data_[pos_++];
            encoded |= static_cast<uint32_t>(byte & 0x7F) << (i * 7);
            if ((byte & 0x80) == 0)
                return static_cast<int32_t>(encoded >> 1) ^ -static_cast<int32_t>(encoded & 1u);
        }
        return 0;
    }
    const uint8_t* remaining_data() const { return data_ + pos_; }
    size_t remaining() const { return size_ - pos_; }
    size_t position() const { return pos_; }
    bool at_end() const { return pos_ >= size_; }
    bool failed() const { return failed_; }
    void mark_failed() { failed_ = true; }

private:
    const uint8_t* data_;
    size_t size_;
    size_t pos_ = 0;
    bool failed_ = false;
};

inline constexpr size_t kMaxStorageCount = 16;
inline constexpr size_t kLegacyPayloadBytes = kBlocksPerSubChunk + kBlocksPerSubChunk / 2;

class SubChunk {
public:
    SubChunk() = default;
    SubChunk(uint8_t version, std::optional<int8_t> y_index,
             std::vector<PalettedStorage> storages)
        : version_(version), y_index_(y_index), storages_(std::move(storages)) {}

    static SubChunk decode(const uint8_t* data, size_t size, const BlockIdsResolver& ids) {
        size_t consumed = 0;
        return decode_prefix(data, size, ids, consumed);
    }
    static SubChunk decode_prefix(const uint8_t* data, size_t size,
                                  const BlockIdsResolver& ids, size_t& consumed);
    static SubChunk read(WireReader& reader, const BlockIdsResolver& ids);

    static SubChunk from_runtime_ids(const std::array<uint32_t, kBlocksPerSubChunk>& values) {
        return SubChunk(8, std::nullopt,
                        {PalettedStorage::from_runtime_ids(values)});
    }
    static SubChunk from_runtime_layers(
        const std::vector<std::array<uint32_t, kBlocksPerSubChunk>>& layers);

    uint8_t version() const { return version_; }
    std::optional<int8_t> y_index() const { return y_index_; }
    const std::vector<PalettedStorage>& storages() const { return storages_; }
    std::vector<PalettedStorage>& storages() { return storages_; }
    size_t layer_count() const { return storages_.size(); }
    bool has_no_storages() const { return storages_.empty(); }

    std::optional<uint32_t> runtime_id(size_t layer, uint8_t x, uint8_t y, uint8_t z) const {
        if (layer >= storages_.size()) return std::nullopt;
        return storages_[layer].runtime_id(x, y, z);
    }
    // Canonical id at a cell; missing layers/storages read as air.
    uint32_t block_at(uint8_t x, uint8_t y, uint8_t z, uint32_t air = 0) const {
        auto v = runtime_id(0, x, y, z);
        return v.value_or(air);
    }
    // Sets a cell, growing layers with uniform air as needed. Trailing
    // all-air layers are trimmed. Returns true when anything changed.
    bool set_block(size_t layer, uint8_t x, uint8_t y, uint8_t z, uint32_t value, uint32_t air);
    void trim_trailing_air(uint32_t air);

    bool blocks_match(const SubChunk& other) const;
    bool operator==(const SubChunk& o) const {
        return version_ == o.version_ && y_index_ == o.y_index_ && storages_ == o.storages_;
    }

private:
    uint8_t version_ = 8;
    std::optional<int8_t> y_index_;
    std::vector<PalettedStorage> storages_;
};

// Reads one paletted storage (header already unconsumed). Shared with the
// biome decoder, whose palette entries are VarInts instead of NBT.
PalettedStorage read_packed_storage(
    WireReader& reader, uint8_t bits,
    const std::function<uint32_t(WireReader&)>& entry_reader);

// Encodes a v8 runtime-palette sub-chunk (test fixtures / tooling).
std::vector<uint8_t> encode_subchunk_v8(const SubChunk& section,
                                        const std::function<uint32_t(uint32_t canonical)>& to_network);
void append_var_i32(std::vector<uint8_t>& out, int32_t value);
void append_u16le(std::vector<uint8_t>& out, uint16_t value);

} // namespace obsidian
