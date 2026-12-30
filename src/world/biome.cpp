#include "biome.hpp"

#include <algorithm>
#include <map>

namespace obsidian {

DecodedBiomeColumn DecodedBiomeColumn::decode(int32_t base_sub_chunk_y, size_t storage_count,
                                              const uint8_t* data, size_t size,
                                              uint32_t default_biome,
                                              const std::function<uint32_t(uint16_t)>& resolve) {
    DecodedBiomeColumn column;
    column.base_y_ = base_sub_chunk_y;
    WireReader reader(data, size);
    std::vector<std::optional<PalettedStorage>> slots(storage_count);
    for (size_t i = 0; i < storage_count; ++i) {
        if (reader.at_end()) { slots[i] = std::nullopt; continue; }
        uint8_t header = reader.read_u8();
        uint8_t field = header >> 1;
        auto entry = [&]() -> uint32_t {
            return resolve(static_cast<uint16_t>(reader.read_var_i32()));
        };
        if (field == 0x7F) {
            slots[i] = std::nullopt;
        } else if (field == 0) {
            slots[i] = PalettedStorage::uniform(entry());
        } else if (is_packed_bits(field)) {
            slots[i] = read_packed_storage(reader, field,
                                           [&](WireReader&) { return entry(); });
        } else {
            reader.skip_to_end();
            slots[i] = std::nullopt;
        }
    }
    column.bytes_consumed_ = reader.position();

    // Index of the last present storage.
    long last = -1;
    for (size_t i = 0; i < slots.size(); ++i)
        if (slots[i]) last = static_cast<long>(i);
    size_t present_count = last < 0 ? 0 : static_cast<size_t>(last) + 1;

    auto fallback = std::make_shared<BiomeStorage>(PalettedStorage::uniform(default_biome));
    std::shared_ptr<BiomeStorage> extruded;
    if (last >= 0) {
        const PalettedStorage& top = *slots[static_cast<size_t>(last)];
        if (top.is_uniform()) {
            extruded = std::make_shared<BiomeStorage>(top);
        } else {
            std::array<uint32_t, 256> columns{};
            for (size_t x = 0; x < 16; ++x)
                for (size_t z = 0; z < 16; ++z)
                    columns[x * 16 + z] = top.runtime_id(static_cast<uint8_t>(x), 15,
                                                         static_cast<uint8_t>(z));
            extruded = std::make_shared<BiomeStorage>(PalettedStorage::from_columns(columns));
        }
    }

    column.storages_.reserve(storage_count);
    for (size_t i = 0; i < storage_count; ++i) {
        if (slots[i]) {
            column.storages_.push_back(std::make_shared<BiomeStorage>(std::move(*slots[i])));
        } else if (extruded && i >= present_count) {
            column.storages_.push_back(extruded);
        } else {
            column.storages_.push_back(fallback);
        }
    }
    return column;
}

const std::unordered_map<uint32_t, std::string>& BiomeTintTable::biome_names() {
    static const std::unordered_map<uint32_t, std::string> names = {
        {1, "plains"},   {2, "desert"},      {3, "mountains"},   {4, "forest"},
        {5, "taiga"},    {6, "snowy_tundra"}, {7, "snowy_mountains"}, {8, "ice_plains"},
        {9, "ice_mountains_spikes"}, {12, "desert_hills"}, {13, "forest_hills"},
        {14, "taiga_hills"}, {21, "jungle"}, {22, "jungle_hills"}, {29, "ocean"},
        {30, "deep_ocean"}, {38, "river"}, {44, "windswept_hills"}, {46, "swamp"},
        {48, "savanna"}, {184, "stony_peaks"},
    };
    return names;
}

uint32_t BiomeTintTable::biome_id_for_name(const std::string& name, uint32_t fallback) {
    for (const auto& [id, n] : biome_names())
        if (n == name) return id;
    return fallback;
}

uint32_t BiomeTintTable::tint_rgb(uint32_t biome_id, int tint_kind) const {
    auto it = overrides_.find({biome_id, tint_kind});
    if (it != overrides_.end()) return it->second;
    if (tint_kind == 2) return 0x3F76E4; // water
    // Grass/foliage per-biome approximations (vanilla-tuned constants).
    switch (biome_id) {
        case 2: return 0xBFB755;          // desert grass (dry)
        case 6: case 8: return 0xBFCFC0;  // snowy tundra / ice plains pale
        case 46: return 0x6B8E3E;         // swamp
        case 48: return 0xB9C05A;         // savanna
        case 21: case 22: return 0x59C93C; // jungle lush
        default:
            if (tint_kind == 1) return 0x48B518; // foliage default
            return 0x91BD59;                      // grass plains
    }
}

} // namespace obsidian
