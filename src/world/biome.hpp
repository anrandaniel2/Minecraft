#pragma once
// Biome storage: palette-native like blocks (never expanded to a flat
// 4096 array). A decoded column carries one storage per sub-chunk from
// its base Y upward. Empty slots below the last decoded storage take
// the dimension fallback; slots above it repeat that storage's top
// layer (extruded), matching reference decoding.
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "palette.hpp"
#include "sub_chunk.hpp"

namespace obsidian {

using BiomeStorage = PalettedStorage;

class DecodedBiomeColumn {
public:
    static DecodedBiomeColumn decode(int32_t base_sub_chunk_y, size_t storage_count,
                                     const uint8_t* data, size_t size, uint32_t default_biome,
                                     const std::function<uint32_t(uint16_t)>& resolve);

    int32_t base_sub_chunk_y() const { return base_y_; }
    size_t size() const { return storages_.size(); }
    bool empty() const { return storages_.empty(); }
    size_t bytes_consumed() const { return bytes_consumed_; }
    const std::shared_ptr<BiomeStorage>& storage_at_index(size_t i) const {
        static const std::shared_ptr<BiomeStorage> none;
        return i < storages_.size() ? storages_[i] : none;
    }
    std::shared_ptr<BiomeStorage> storage(int32_t sub_chunk_y) const {
        int64_t offset = static_cast<int64_t>(sub_chunk_y) - base_y_;
        if (offset < 0 || static_cast<size_t>(offset) >= storages_.size()) return nullptr;
        return storages_[static_cast<size_t>(offset)];
    }
    uint32_t biome_at(uint8_t x, uint8_t y, uint8_t z, uint32_t fallback) const {
        // y is local to the correct sub-chunk; caller picks the storage.
        (void)x; (void)y; (void)z;
        return fallback;
    }

private:
    int32_t base_y_ = 0;
    std::vector<std::shared_ptr<BiomeStorage>> storages_;
    size_t bytes_consumed_ = 0;
};

// Tint colours per biome/tint kind. Bedrock pack biome JSON can override
// these at load time; values here are the builtin vanilla approximations
// used before a pack supplies its own (documented in docs).
struct BiomeTintTable {
    // Returns packed RGB (0xRRGGBB) for a biome id and tint kind.
    uint32_t tint_rgb(uint32_t biome_id, int tint_kind) const; // 0 grass, 1 foliage, 2 water
    void set_tint(uint32_t biome_id, int tint_kind, uint32_t rgb) {
        overrides_[{biome_id, tint_kind}] = rgb;
    }
    // Builtin biome id -> name registry (subset).
    static const std::unordered_map<uint32_t, std::string>& biome_names();
    static uint32_t biome_id_for_name(const std::string& name, uint32_t fallback);

private:
    std::map<std::pair<uint32_t, int>, uint32_t> overrides_;
};

} // namespace obsidian
