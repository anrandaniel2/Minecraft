#include "sub_chunk.hpp"

#include <algorithm>

namespace obsidian {

void append_var_i32(std::vector<uint8_t>& out, int32_t value) {
    uint32_t encoded = (static_cast<uint32_t>(value) << 1) ^
                       static_cast<uint32_t>(value >> 31);
    for (int i = 0; i < 5; ++i) {
        uint8_t byte = static_cast<uint8_t>(encoded & 0x7F);
        encoded >>= 7;
        if (encoded != 0) byte |= 0x80;
        out.push_back(byte);
        if (encoded == 0) break;
    }
}

void append_u16le(std::vector<uint8_t>& out, uint16_t value) {
    out.push_back(static_cast<uint8_t>(value & 0xFF));
    out.push_back(static_cast<uint8_t>((value >> 8) & 0xFF));
}

PalettedStorage read_packed_storage(
    WireReader& reader, uint8_t bits,
    const std::function<uint32_t(WireReader&)>& entry_reader) {
    std::vector<uint32_t> words(word_count_for_bits(bits), 0);
    const uint8_t* raw = nullptr;
    if (reader.read_exact(words.size() * 4, raw)) {
        for (size_t i = 0; i < words.size(); ++i) {
            words[i] = static_cast<uint32_t>(raw[i * 4]) |
                       (static_cast<uint32_t>(raw[i * 4 + 1]) << 8) |
                       (static_cast<uint32_t>(raw[i * 4 + 2]) << 16) |
                       (static_cast<uint32_t>(raw[i * 4 + 3]) << 24);
        }
    }
    size_t max_palette_len = std::min<size_t>(size_t{1} << bits, kBlocksPerSubChunk);
    int32_t requested = reader.read_var_i32();
    long long clamped = requested;
    if (clamped < 1) clamped = 1;
    if (clamped > static_cast<long long>(max_palette_len)) clamped = max_palette_len;
    std::vector<uint32_t> palette;
    palette.reserve(static_cast<size_t>(clamped));
    for (long long i = 0; i < clamped; ++i) palette.push_back(entry_reader(reader));
    return PalettedStorage::from_packed(bits, std::move(words), std::move(palette));
}

namespace {

PalettedStorage read_block_storage(WireReader& reader, const BlockIdsResolver& ids) {
    uint8_t header = reader.read_u8();
    bool persistent = (header & 1) == 0;
    auto read_entry = [&]() -> uint32_t {
        if (persistent) {
            NbtParseResult parsed =
                parse_nbt_root(reader.remaining_data(), reader.remaining());
            reader.skip(parsed.consumed);
            if (!parsed.consumed) reader.mark_failed();
            if (parsed.ok && parsed.value) return ids.resolve_persistent(*parsed.value);
            reader.mark_failed();
            return ids.air;
        }
        return ids.resolve_network(static_cast<uint32_t>(reader.read_var_i32()));
    };
    uint8_t bits_field = header >> 1;
    if (bits_field == 0 || bits_field == 0x7F) {
        return PalettedStorage::uniform(read_entry());
    }
    if (is_packed_bits(bits_field)) {
        return read_packed_storage(reader, bits_field,
                                   [&](WireReader&) { return read_entry(); });
    }
    // Vanilla leaves a null layer for unknown widths, reading back as air.
    return PalettedStorage::uniform(ids.air);
}

} // namespace

SubChunk SubChunk::read(WireReader& reader, const BlockIdsResolver& ids) {
    uint8_t version = reader.read_u8();
    if (version == 0 || (version >= 2 && version <= 7)) {
        reader.skip(kLegacyPayloadBytes);
        return SubChunk(version, std::nullopt, {});
    }
    size_t storage_count = 1;
    if (version > 7) storage_count = std::min<size_t>(reader.read_u8(), 2);
    std::optional<int8_t> y_index;
    if (version > 8) y_index = static_cast<int8_t>(reader.read_u8());
    std::vector<PalettedStorage> storages;
    storages.reserve(storage_count);
    for (size_t i = 0; i < storage_count; ++i) {
        if (version > 9) {
            // [[gap]] Newer wire versions restructure layer payloads; the
            // reference provisionally keeps uniform air layers here.
            storages.push_back(PalettedStorage::uniform(ids.air));
        } else {
            storages.push_back(read_block_storage(reader, ids));
        }
    }
    return SubChunk(version, y_index, std::move(storages));
}

SubChunk SubChunk::decode_prefix(const uint8_t* data, size_t size,
                                 const BlockIdsResolver& ids, size_t& consumed) {
    WireReader reader(data, size);
    SubChunk section = read(reader, ids);
    consumed = reader.position();
    return section;
}

SubChunk SubChunk::from_runtime_layers(
    const std::vector<std::array<uint32_t, kBlocksPerSubChunk>>& layers) {
    std::vector<PalettedStorage> storages;
    storages.reserve(layers.size());
    for (const auto& layer : layers) storages.push_back(PalettedStorage::from_runtime_ids(layer));
    return SubChunk(8, std::nullopt, std::move(storages));
}

bool SubChunk::set_block(size_t layer, uint8_t x, uint8_t y, uint8_t z, uint32_t value,
                         uint32_t air) {
    if (layer >= kMaxStorageCount) return false;
    bool changed = false;
    if (layer >= storages_.size()) {
        // Growing layers with the same value is a no-op for reads (missing = air).
        if (value == air) return false;
        while (storages_.size() <= layer) storages_.push_back(PalettedStorage::uniform(air));
        changed = true;
    }
    changed = storages_[layer].set_at(linear_index(x, y, z), value) || changed;
    if (changed) trim_trailing_air(air);
    return changed;
}

void SubChunk::trim_trailing_air(uint32_t air) {
    while (!storages_.empty() && storages_.back().contains_only(air)) storages_.pop_back();
}

bool SubChunk::blocks_match(const SubChunk& other) const {
    if (storages_.size() != other.storages_.size()) return false;
    for (size_t layer = 0; layer < storages_.size(); ++layer) {
        for (size_t i = 0; i < kBlocksPerSubChunk; ++i) {
            if (storages_[layer].runtime_id_at(i) != other.storages_[layer].runtime_id_at(i))
                return false;
        }
    }
    return true;
}

std::vector<uint8_t> encode_subchunk_v8(
    const SubChunk& section,
    const std::function<uint32_t(uint32_t canonical)>& to_network) {
    std::vector<uint8_t> out;
    out.push_back(8);
    out.push_back(static_cast<uint8_t>(std::min(section.layer_count(), size_t{2})));
    for (const auto& storage : section.storages()) {
        uint8_t bits = storage.bits_per_index();
        if (bits == 0) {
            out.push_back(0x01); // width 0, runtime palette
            append_var_i32(out, static_cast<int32_t>(to_network(storage.palette()[0])));
            continue;
        }
        out.push_back(static_cast<uint8_t>((bits << 1) | 1));
        for (uint32_t word : storage.words()) {
            out.push_back(static_cast<uint8_t>(word & 0xFF));
            out.push_back(static_cast<uint8_t>((word >> 8) & 0xFF));
            out.push_back(static_cast<uint8_t>((word >> 16) & 0xFF));
            out.push_back(static_cast<uint8_t>((word >> 24) & 0xFF));
        }
        append_var_i32(out, static_cast<int32_t>(storage.palette().size()));
        for (uint32_t v : storage.palette())
            append_var_i32(out, static_cast<int32_t>(to_network(v)));
    }
    return out;
}

} // namespace obsidian
