#pragma once
// Client-side world store: sparse chunk columns keyed by (dimension, x, z),
// each holding shared immutable-ish sub-chunks, an optional biome column
// and block entities, plus per-section light channels. Block reads/writes
// take world coordinates and resolve chunk/section/local addressing here,
// so gameplay and meshing never touch flat per-block arrays directly.
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "../engine/core/math.hpp"
#include "biome.hpp"
#include "block_def.hpp"
#include "light.hpp"
#include "sub_chunk.hpp"

namespace obsidian {

struct ChunkKey {
    int32_t dimension = 0;
    int32_t x = 0, z = 0;
    bool operator==(const ChunkKey& o) const { return dimension == o.dimension && x == o.x && z == o.z; }
    bool operator<(const ChunkKey& o) const {
        if (dimension != o.dimension) return dimension < o.dimension;
        if (x != o.x) return x < o.x;
        return z < o.z;
    }
};
struct ChunkKeyHash {
    size_t operator()(const ChunkKey& k) const noexcept {
        size_t h = std::hash<int32_t>{}(k.dimension * 91823);
        h ^= std::hash<int32_t>{}(k.x + 0x9e3779b9 + (h << 6) + (h >> 2));
        h ^= std::hash<int32_t>{}(k.z + 0x9e3779b9 + (h << 6) + (h >> 2));
        return h;
    }
};

struct SubChunkKey {
    int32_t dimension = 0;
    int32_t x = 0, y = 0, z = 0;
    bool operator==(const SubChunkKey& o) const {
        return dimension == o.dimension && x == o.x && y == o.y && z == o.z;
    }
    bool operator<(const SubChunkKey& o) const {
        if (dimension != o.dimension) return dimension < o.dimension;
        if (x != o.x) return x < o.x;
        if (y != o.y) return y < o.y;
        return z < o.z;
    }
};
struct SubChunkKeyHash {
    size_t operator()(const SubChunkKey& k) const noexcept {
        ChunkKey column{k.dimension, k.x, k.z};
        size_t h = ChunkKeyHash{}(column);
        h ^= std::hash<int32_t>{}(k.y + 0x9e3779b9 + (h << 6) + (h >> 2));
        return h;
    }
};

// Vertical extent of a dimension in sub-chunks (StartGame can override).
struct DimensionRange {
    int32_t dimension = 0;
    int32_t min_sub_chunk_y = -4; // block y = -64
    int32_t sub_chunk_count = 24; // up to y = 320
    int32_t min_block_y() const { return min_sub_chunk_y * 16; }
    int32_t max_block_y() const { return (min_sub_chunk_y + sub_chunk_count) * 16 - 1; }
    bool contains_block_y(int32_t y) const { return y >= min_block_y() && y <= max_block_y(); }
};
inline DimensionRange vanilla_dimension_range(int32_t dimension) {
    if (dimension == 1 || dimension == 2) return {dimension, 0, 16}; // nether/end: 0..256
    return {dimension, -4, 24};                                     // overworld: -64..320
}
inline constexpr int32_t kOverworldDimension = 0;
inline constexpr int32_t kNetherDimension = 1;
inline constexpr int32_t kEndDimension = 2;

struct BlockEntityRecord {
    std::string type_id; // e.g. "minecraft:chest"
    IVec3 position{};
    NbtValue nbt; // parsed payload when available
};

struct ChunkColumn {
    std::map<int32_t, std::shared_ptr<SubChunk>> sub_chunks; // by sub-chunk Y
    std::shared_ptr<DecodedBiomeColumn> biomes;
    std::map<IVec3, BlockEntityRecord> block_entities;
    uint64_t revision = 0; // bumped on any mutation
    bool empty() const { return sub_chunks.empty() && !biomes && block_entities.empty(); }
};

struct BlockUpdate {
    int32_t x = 0, y = 0, z = 0; // world block coordinates
    uint8_t layer = 0;
    uint32_t runtime_id = 0; // canonical id (already resolved)
};

class ChunkStore {
public:
    explicit ChunkStore(const BlockRegistry& registry) : registry_(registry) {}

    const BlockRegistry& registry() const { return registry_; }
    uint32_t air() const { return registry_.air_id(); }

    // --- columns / sections ----------------------------------------------
    std::shared_ptr<ChunkColumn> column(const ChunkKey& key, bool create = false) {
        auto it = columns_.find(key);
        if (it != columns_.end()) return it->second;
        if (!create) return nullptr;
        auto col = std::make_shared<ChunkColumn>();
        columns_.emplace(key, col);
        return col;
    }
    std::shared_ptr<const ChunkColumn> column(const ChunkKey& key) const {
        auto it = columns_.find(key);
        return it == columns_.end() ? nullptr : it->second;
    }
    std::shared_ptr<SubChunk> section(const SubChunkKey& key, bool create = false) {
        auto col = column({key.dimension, key.x, key.z}, create);
        if (!col) return nullptr;
        auto it = col->sub_chunks.find(key.y);
        if (it != col->sub_chunks.end()) return it->second;
        if (!create) return nullptr;
        auto section = std::make_shared<SubChunk>();
        col->sub_chunks.emplace(key.y, section);
        return section;
    }
    std::shared_ptr<const SubChunk> section(const SubChunkKey& key) const {
        auto col = column({key.dimension, key.x, key.z});
        if (!col) return nullptr;
        auto it = col->sub_chunks.find(key.y);
        return it == col->sub_chunks.end() ? nullptr : it->second;
    }
    // (const overload resolves through the non-template member above)
    void install_section(const SubChunkKey& key, std::shared_ptr<SubChunk> section) {
        auto col = column({key.dimension, key.x, key.z}, true);
        col->sub_chunks[key.y] = std::move(section);
        ++col->revision;
    }
    bool remove_column(const ChunkKey& key) { return columns_.erase(key) > 0; }
    size_t column_count() const { return columns_.size(); }
    size_t section_count() const {
        size_t n = 0;
        for (const auto& entry : columns_) n += entry.second->sub_chunks.size();
        return n;
    }
    std::vector<ChunkKey> column_keys() const {
        std::vector<ChunkKey> keys;
        keys.reserve(columns_.size());
        for (const auto& [k, c] : columns_) keys.push_back(k);
        return keys;
    }

    // --- block access -----------------------------------------------------
    uint32_t block_at(int32_t dimension, int32_t x, int32_t y, int32_t z) const {
        auto sec = section({dimension, floor_div(x, 16), floor_div(y, 16), floor_div(z, 16)});
        if (!sec) return air();
        return sec->block_at(static_cast<uint8_t>(positive_mod(x, 16)),
                                 static_cast<uint8_t>(positive_mod(y, 16)),
                                 static_cast<uint8_t>(positive_mod(z, 16)), air());
    }
    uint32_t block_at(int32_t dimension, IVec3 pos) const {
        return block_at(dimension, pos.x, pos.y, pos.z);
    }
    // Returns true when the stored block changed. Creating paths build
    // sections on demand; out-of-dimension-Y writes are dropped (false).
    bool set_block(int32_t dimension, int32_t x, int32_t y, int32_t z, uint32_t canonical,
                   uint8_t layer = 0);
    bool set_block(int32_t dimension, IVec3 pos, uint32_t canonical, uint8_t layer = 0) {
        return set_block(dimension, pos.x, pos.y, pos.z, canonical, layer);
    }
    // Applies a batch of block updates (already canonical-resolved),
    // grouped internally by section. Returns the number of cells changed.
    size_t apply_block_updates(int32_t dimension, const std::vector<BlockUpdate>& updates);

    // --- biomes -----------------------------------------------------------
    void install_biomes(const ChunkKey& key, std::shared_ptr<DecodedBiomeColumn> biomes) {
        auto col = column(key, true);
        col->biomes = std::move(biomes);
        ++col->revision;
    }
    uint32_t biome_at(int32_t dimension, int32_t x, int32_t y, int32_t z,
                      uint32_t fallback) const {
        auto col = column({dimension, floor_div(x, 16), floor_div(z, 16)});
        if (!col || !col->biomes) return fallback;
        auto storage = col->biomes->storage(floor_div(y, 16));
        if (!storage) return fallback;
        return storage->runtime_id(static_cast<uint8_t>(positive_mod(x, 16)),
                                   static_cast<uint8_t>(positive_mod(y, 16)),
                                   static_cast<uint8_t>(positive_mod(z, 16)));
    }

    // --- block entities ---------------------------------------------------
    void set_block_entity(const ChunkKey& key, BlockEntityRecord record) {
        auto col = column(key, true);
        col->block_entities[record.position] = std::move(record);
        ++col->revision;
    }
    const BlockEntityRecord* block_entity(int32_t dimension, IVec3 pos) const {
        auto col = column({dimension, floor_div(pos.x, 16), floor_div(pos.z, 16)});
        if (!col) return nullptr;
        auto it = col->block_entities.find(pos);
        return it == col->block_entities.end() ? nullptr : &it->second;
    }

    // --- light ------------------------------------------------------------
    SubChunkLight& light_section(const SubChunkKey& key) {
        auto it = light_.find(key);
        if (it != light_.end()) return it->second;
        return light_.emplace(key, SubChunkLight{}).first->second;
    }
    const SubChunkLight* light_section(const SubChunkKey& key) const {
        auto it = light_.find(key);
        return it == light_.end() ? nullptr : &it->second;
    }
    uint8_t light_at(int32_t dimension, int32_t x, int32_t y, int32_t z, bool sky) const {
        SubChunkKey key{dimension, floor_div(x, 16), floor_div(y, 16), floor_div(z, 16)};
        const SubChunkLight* light = light_section(key);
        if (!light) return sky ? 15 : 0;
        size_t index = linear_index(static_cast<uint8_t>(positive_mod(x, 16)),
                                    static_cast<uint8_t>(positive_mod(y, 16)),
                                    static_cast<uint8_t>(positive_mod(z, 16)));
        return sky ? light->sky.get(index) : light->block.get(index);
    }
    bool set_light_at(int32_t dimension, int32_t x, int32_t y, int32_t z, bool sky, uint8_t value) {
        SubChunkKey key{dimension, floor_div(x, 16), floor_div(y, 16), floor_div(z, 16)};
        SubChunkLight& light = light_section(key);
        size_t index = linear_index(static_cast<uint8_t>(positive_mod(x, 16)),
                                    static_cast<uint8_t>(positive_mod(y, 16)),
                                    static_cast<uint8_t>(positive_mod(z, 16)));
        auto& channel = sky ? light.sky : light.block;
        auto changed = channel.set(index, value);
        return changed.value_or(false);
    }
    // Full-bright fallback used until the light solver has run on a region.
    void fill_light_uniform(const SubChunkKey& key, uint8_t sky, uint8_t block) {
        SubChunkLight& light = light_section(key);
        light.sky.fill(sky > 15 ? 15 : sky);
        light.block.fill(block > 15 ? 15 : block);
    }

    // Dimension ranges (StartGame-advertised overrides land here).
    void set_dimension_range(DimensionRange range) { ranges_[range.dimension] = range; }
    DimensionRange dimension_range(int32_t dimension) const {
        auto it = ranges_.find(dimension);
        return it == ranges_.end() ? vanilla_dimension_range(dimension) : it->second;
    }

    // Decodes a run of section payloads plus an optional biome tail into
    // one column. `base_sub_chunk_y` is the Y of the first section.
    // Returns sections installed.
    size_t decode_column(const ChunkKey& key, int32_t base_sub_chunk_y, const uint8_t* data,
                         size_t size, const BlockIdsResolver& ids, size_t* consumed_out = nullptr);

private:
    const BlockRegistry& registry_;
    std::unordered_map<ChunkKey, std::shared_ptr<ChunkColumn>, ChunkKeyHash> columns_;
    std::unordered_map<SubChunkKey, SubChunkLight, SubChunkKeyHash> light_;
    std::unordered_map<int32_t, DimensionRange> ranges_;
};

} // namespace obsidian
