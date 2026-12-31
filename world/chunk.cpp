#include "world/chunk.h"

#include "protocol/nbt.h"

#include <algorithm>
#include <array>
#include <cstring>

namespace obsidian {
namespace {

constexpr std::array<std::uint8_t, 9> kSupportedBits{0, 1, 2, 3, 4, 5, 6, 8, 16};
constexpr std::array<std::uint8_t, 8> kPackedBits{1, 2, 3, 4, 5, 6, 8, 16};

class StreamReader {
public:
    StreamReader(const std::uint8_t* bytes, std::size_t size) : bytes_(bytes), size_(size) {}

    bool u8(std::uint8_t& value) {
        if (position_ >= size_) return false;
        value = bytes_[position_++];
        return true;
    }

    bool raw(std::uint8_t* output, std::size_t count) {
        if (count > size_ - position_) return false;
        if (output && count) std::memcpy(output, bytes_ + position_, count);
        position_ += count;
        return true;
    }

    bool var_i32(std::int32_t& value) {
        std::uint32_t encoded = 0;
        for (unsigned index = 0; index < 5; ++index) {
            std::uint8_t byte = 0;
            if (!u8(byte)) return false;
            encoded |= static_cast<std::uint32_t>(byte & 0x7f) << (index * 7);
            if ((byte & 0x80) == 0) {
                value = static_cast<std::int32_t>((encoded >> 1) ^ (0u - (encoded & 1u)));
                return true;
            }
        }
        return false;
    }

    std::size_t position() const { return position_; }
    std::size_t remaining() const { return size_ - position_; }
    const std::uint8_t* current() const { return bytes_ + position_; }
    void advance(std::size_t count) { position_ += count; }

private:
    const std::uint8_t* bytes_ = nullptr;
    std::size_t size_ = 0;
    std::size_t position_ = 0;
};

void append_u32(std::vector<std::uint8_t>& output, std::uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8) {
        output.push_back(static_cast<std::uint8_t>(value >> shift));
    }
}

void append_var_i32(std::vector<std::uint8_t>& output, std::int32_t value) {
    std::uint32_t encoded = (static_cast<std::uint32_t>(value) << 1) ^
                            static_cast<std::uint32_t>(value >> 31);
    do {
        std::uint8_t byte = encoded & 0x7f;
        encoded >>= 7;
        if (encoded) byte |= 0x80;
        output.push_back(byte);
    } while (encoded);
}

bool decode_storage(StreamReader& reader, PalettedStorage& output, std::string* error) {
    std::uint8_t header = 0;
    if (!reader.u8(header)) {
        if (error) *error = "missing block storage header";
        return false;
    }
    const bool persistent = (header & 1u) == 0;
    const auto read_value = [&](std::uint32_t& value) -> bool {
        if (!persistent) {
            std::int32_t decoded = 0;
            if (!reader.var_i32(decoded)) {
                if (error) *error = "truncated runtime block palette entry";
                return false;
            }
            value = static_cast<std::uint32_t>(decoded);
            return true;
        }
        constexpr std::size_t max_entry_bytes = 1024 * 1024;
        const auto count = std::min(reader.remaining(), max_entry_bytes);
        const auto entry = nbt::read_block_entry(reader.current(), count);
        if (!entry.valid || entry.bytes_consumed == 0) {
            if (error) *error = "invalid persistent block palette NBT";
            return false;
        }
        reader.advance(entry.bytes_consumed);
        value = BlockRegistry::instance().id_from_name(entry.block_name);
        return true;
    };

    const auto kind = static_cast<std::uint8_t>(header >> 1);
    if (kind == 0 || kind == 0x7f) {
        std::uint32_t value = 0;
        if (!read_value(value)) return false;
        output = PalettedStorage::uniform(value);
        return true;
    }
    if (std::find(kPackedBits.begin(), kPackedBits.end(), kind) == kPackedBits.end()) {
        // Unknown storage widths are null/air layers in the Bedrock stream. They do not
        // carry a payload that can be safely guessed at.
        output = PalettedStorage::uniform(0);
        return true;
    }

    const auto bits = kind;
    std::vector<std::uint32_t> words(PalettedStorage::word_count(bits));
    for (auto& word : words) {
        std::array<std::uint8_t, 4> bytes{};
        if (!reader.raw(bytes.data(), bytes.size())) {
            if (error) *error = "truncated packed block words";
            return false;
        }
        word = static_cast<std::uint32_t>(bytes[0]) |
               (static_cast<std::uint32_t>(bytes[1]) << 8) |
               (static_cast<std::uint32_t>(bytes[2]) << 16) |
               (static_cast<std::uint32_t>(bytes[3]) << 24);
    }

    std::int32_t palette_length = 0;
    if (!reader.var_i32(palette_length)) {
        if (error) *error = "missing block palette length";
        return false;
    }
    const auto maximum = std::min<std::size_t>(kBlocksPerSubChunk, std::size_t{1} << bits);
    palette_length = std::clamp(palette_length, 1, static_cast<std::int32_t>(maximum));
    std::vector<std::uint32_t> palette(static_cast<std::size_t>(palette_length));
    for (auto& value : palette) {
        if (!read_value(value)) return false;
    }

    // Bedrock tolerates malformed indices by resolving them to palette entry zero.
    const auto per_word = 32u / bits;
    for (auto& word : words) {
        for (std::size_t slot = 0; slot < per_word; ++slot) {
            const auto shift = slot * bits;
            const auto mask = ((std::uint32_t{1} << bits) - 1u) << shift;
            if (((word & mask) >> shift) >= static_cast<std::uint32_t>(palette.size())) word &= ~mask;
        }
    }
    output = PalettedStorage::from_packed(bits, std::move(words), std::move(palette));
    return true;
}

} // namespace

std::size_t PalettedStorage::word_count(std::uint8_t bits) {
    if (bits == 0) return 0;
    const auto per_word = 32u / bits;
    return per_word == 0 ? 0 : (kBlocksPerSubChunk + per_word - 1) / per_word;
}

std::uint8_t PalettedStorage::bits_for_palette(std::size_t palette_size) {
    for (const auto bits : kSupportedBits) {
        if (bits == 16 || palette_size <= (std::size_t{1} << bits)) return bits;
    }
    return 16;
}

PalettedStorage PalettedStorage::uniform(std::uint32_t runtime_id) {
    PalettedStorage result;
    result.palette_ = {runtime_id};
    return result;
}

PalettedStorage PalettedStorage::from_packed(std::uint8_t bits, std::vector<std::uint32_t> words,
                                             std::vector<std::uint32_t> palette) {
    PalettedStorage result;
    result.bits_ = bits;
    result.words_ = std::move(words);
    result.palette_ = palette.empty() ? std::vector<std::uint32_t>{0} : std::move(palette);
    result.words_.resize(word_count(bits), 0);
    return result;
}

PalettedStorage PalettedStorage::from_runtime_ids(
    const std::array<std::uint32_t, kBlocksPerSubChunk>& values) {
    PalettedStorage result;
    result.rebuild_from_values(values);
    return result;
}

void PalettedStorage::rebuild_from_values(
    const std::array<std::uint32_t, kBlocksPerSubChunk>& values) {
    std::vector<std::uint32_t> palette;
    std::array<std::uint32_t, kBlocksPerSubChunk> indices{};
    for (std::size_t i = 0; i < values.size(); ++i) {
        auto it = std::find(palette.begin(), palette.end(), values[i]);
        if (it == palette.end()) {
            palette.push_back(values[i]);
            it = std::prev(palette.end());
        }
        indices[i] = static_cast<std::uint32_t>(it - palette.begin());
    }
    bits_ = bits_for_palette(palette.size());
    palette_ = std::move(palette);
    words_.assign(word_count(bits_), 0);
    if (bits_ == 0) return;
    const auto per_word = 32u / bits_;
    for (std::size_t linear = 0; linear < indices.size(); ++linear) {
        const auto word = linear / per_word;
        const auto slot = linear % per_word;
        words_[word] |= indices[linear] << (slot * bits_);
    }
}

std::size_t PalettedStorage::palette_index(std::size_t linear) const {
    if (linear >= kBlocksPerSubChunk || bits_ == 0) return 0;
    const auto per_word = 32u / bits_;
    const auto word = linear / per_word;
    if (word >= words_.size()) return 0;
    const auto shift = (linear % per_word) * bits_;
    const auto mask = (std::uint32_t{1} << bits_) - 1u;
    return (words_[word] >> shift) & mask;
}

std::uint32_t PalettedStorage::runtime_id_linear(std::size_t linear) const {
    if (palette_.empty()) return 0;
    const auto index = palette_index(linear);
    return index < palette_.size() ? palette_[index] : 0;
}

std::uint32_t PalettedStorage::runtime_id(std::uint8_t x, std::uint8_t y, std::uint8_t z) const {
    if (x >= 16 || y >= 16 || z >= 16) return 0;
    const auto linear = (static_cast<std::size_t>(x) << 8) |
                        (static_cast<std::size_t>(z) << 4) | y;
    return runtime_id_linear(linear);
}

bool PalettedStorage::set_runtime_id_linear(std::size_t linear, std::uint32_t runtime_id) {
    if (linear >= kBlocksPerSubChunk || runtime_id_linear(linear) == runtime_id) return false;
    std::array<std::uint32_t, kBlocksPerSubChunk> values{};
    for (std::size_t i = 0; i < values.size(); ++i) values[i] = runtime_id_linear(i);
    values[linear] = runtime_id;
    rebuild_from_values(values);
    return true;
}

bool PalettedStorage::set_runtime_id(std::uint8_t x, std::uint8_t y, std::uint8_t z,
                                     std::uint32_t runtime_id) {
    if (x >= 16 || y >= 16 || z >= 16) return false;
    const auto linear = (static_cast<std::size_t>(x) << 8) |
                        (static_cast<std::size_t>(z) << 4) | y;
    return set_runtime_id_linear(linear, runtime_id);
}

std::size_t PalettedStorage::retained_bytes() const {
    return words_.capacity() * sizeof(std::uint32_t) +
           palette_.capacity() * sizeof(std::uint32_t);
}

std::vector<std::uint8_t> PalettedStorage::encode_network_payload() const {
    std::vector<std::uint8_t> output;
    output.push_back(static_cast<std::uint8_t>((bits_ << 1) | 1u));
    if (bits_ == 0) {
        append_var_i32(output, static_cast<std::int32_t>(palette_.empty() ? 0 : palette_[0]));
        return output;
    }
    for (const auto word : words_) append_u32(output, word);
    append_var_i32(output, static_cast<std::int32_t>(palette_.size()));
    for (const auto value : palette_) append_var_i32(output, static_cast<std::int32_t>(value));
    return output;
}

SubChunk SubChunk::decode(const std::uint8_t* bytes, std::size_t size,
                          std::size_t* consumed, std::string* error) {
    if (error) error->clear();
    StreamReader reader(bytes, size);
    SubChunk result;
    std::uint8_t version = 0;
    if (!reader.u8(version)) {
        if (error) *error = "empty sub-chunk";
        if (consumed) *consumed = 0;
        return result;
    }
    result.version_ = version;

    if (version == 0 || (version >= 2 && version <= 7)) {
        std::array<std::uint32_t, kBlocksPerSubChunk> values{};
        std::array<std::uint8_t, kBlocksPerSubChunk> ids{};
        std::array<std::uint8_t, kBlocksPerSubChunk / 2> data{};
        if (!reader.raw(ids.data(), ids.size()) || !reader.raw(data.data(), data.size())) {
            if (error) *error = "truncated legacy sub-chunk";
            if (consumed) *consumed = reader.position();
            return result;
        }
        for (std::size_t i = 0; i < values.size(); ++i) {
            const auto nibble = (i & 1) ? (data[i / 2] >> 4) : (data[i / 2] & 0x0f);
            values[i] = BlockRegistry::instance().from_legacy(ids[i], nibble);
        }
        result.layers_ = {PalettedStorage::from_runtime_ids(values)};
        if (consumed) *consumed = reader.position();
        return result;
    }

    std::uint8_t storage_count = 1;
    if (version > 7 && !reader.u8(storage_count)) {
        if (error) *error = "missing sub-chunk storage count";
        if (consumed) *consumed = reader.position();
        return result;
    }
    storage_count = std::min<std::uint8_t>(storage_count, kMaxStorageLayers);
    if (version > 8) {
        std::uint8_t y = 0;
        if (!reader.u8(y)) {
            if (error) *error = "missing sub-chunk Y index";
            if (consumed) *consumed = reader.position();
            return result;
        }
        result.y_index_ = static_cast<std::int8_t>(y);
    }

    result.layers_.clear();
    for (std::size_t layer = 0; layer < storage_count; ++layer) {
        if (version > 9) {
            result.layers_.push_back(PalettedStorage::uniform(0));
            continue;
        }
        PalettedStorage storage;
        if (!decode_storage(reader, storage, error)) {
            if (consumed) *consumed = reader.position();
            return result;
        }
        result.layers_.push_back(std::move(storage));
    }
    if (result.layers_.empty()) result.layers_.push_back(PalettedStorage::uniform(0));
    if (consumed) *consumed = reader.position();
    return result;
}

std::uint32_t SubChunk::runtime_id(std::size_t layer, std::uint8_t x, std::uint8_t y,
                                   std::uint8_t z) const {
    return layer < layers_.size() ? layers_[layer].runtime_id(x, y, z) : 0;
}

bool SubChunk::set_runtime_id(std::size_t layer, std::uint8_t x, std::uint8_t y, std::uint8_t z,
                              std::uint32_t runtime_id) {
    if (layer >= kMaxStorageLayers || x >= 16 || y >= 16 || z >= 16) return false;
    if (layer >= layers_.size()) layers_.resize(layer + 1, PalettedStorage::uniform(0));
    return layers_[layer].set_runtime_id(x, y, z, runtime_id);
}

std::size_t SubChunk::retained_bytes() const {
    std::size_t total = 0;
    for (const auto& layer : layers_) total += layer.retained_bytes();
    return total;
}

int floor_div(int value, int divisor) {
    int quotient = value / divisor;
    const int remainder = value % divisor;
    if (remainder != 0 && ((remainder < 0) != (divisor < 0))) --quotient;
    return quotient;
}

const SubChunk* Chunk::section(int y_index) const {
    const auto it = sections_.find(y_index);
    return it == sections_.end() ? nullptr : &it->second;
}

SubChunk* Chunk::section(int y_index) {
    const auto it = sections_.find(y_index);
    return it == sections_.end() ? nullptr : &it->second;
}

void Chunk::put_section(const SubChunk& section) {
    sections_.insert_or_assign(section.y_index(), section);
    ++revision_;
}

std::uint32_t Chunk::get_block(int x, int y, int z) const {
    const auto local_x = x - key_.x * 16;
    const auto local_z = z - key_.z * 16;
    if (local_x < 0 || local_x >= 16 || local_z < 0 || local_z >= 16) return 0;
    const auto section_y = floor_div(y, 16);
    const auto local_y = y - section_y * 16;
    const auto* found = section(section_y);
    return found ? found->runtime_id(0, static_cast<std::uint8_t>(local_x),
                                      static_cast<std::uint8_t>(local_y),
                                      static_cast<std::uint8_t>(local_z)) : 0;
}

bool Chunk::set_block(int x, int y, int z, std::uint32_t runtime_id) {
    const auto local_x = x - key_.x * 16;
    const auto local_z = z - key_.z * 16;
    if (local_x < 0 || local_x >= 16 || local_z < 0 || local_z >= 16) return false;
    const auto section_y = floor_div(y, 16);
    const auto local_y = y - section_y * 16;
    auto it = sections_.find(section_y);
    if (it == sections_.end()) it = sections_.emplace(section_y, SubChunk(section_y)).first;
    if (!it->second.set_runtime_id(0, static_cast<std::uint8_t>(local_x),
                                   static_cast<std::uint8_t>(local_y),
                                   static_cast<std::uint8_t>(local_z), runtime_id)) return false;
    ++revision_;
    return true;
}

std::size_t Chunk::retained_bytes() const {
    std::size_t total = sizeof(*this) + biomes_.size();
    for (const auto& [y, section] : sections_) total += section.retained_bytes();
    return total;
}

bool decode_level_chunk(const std::uint8_t* bytes, std::size_t size, int first_subchunk_y,
                        std::size_t subchunk_count, Chunk& chunk, std::size_t* consumed,
                        std::string* error) {
    if (subchunk_count > 256) {
        if (error) *error = "too many sub-chunks in level chunk";
        return false;
    }
    StreamReader reader(bytes, size);
    for (std::size_t index = 0; index < subchunk_count && reader.remaining() > 0; ++index) {
        std::size_t used = 0;
        std::string decode_error;
        auto section = SubChunk::decode(reader.current(), reader.remaining(), &used, &decode_error);
        reader.advance(std::min(used, reader.remaining()));
        if (!decode_error.empty()) {
            if (error) *error = decode_error;
            return false;
        }
        section.set_y_index(first_subchunk_y + static_cast<int>(index & 0xff));
        chunk.put_section(section);
    }
    if (consumed) *consumed = reader.position();
    return true;
}

} // namespace obsidian
