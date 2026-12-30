#include "chunk_store.hpp"

#include <algorithm>

namespace obsidian {

bool ChunkStore::set_block(int32_t dimension, int32_t x, int32_t y, int32_t z,
                           uint32_t canonical, uint8_t layer) {
    DimensionRange range = dimension_range(dimension);
    if (!range.contains_block_y(y)) return false;
    SubChunkKey key{dimension, floor_div(x, 16), floor_div(y, 16), floor_div(z, 16)};
    auto section_ptr = section(key, true);
    bool changed = section_ptr->set_block(
        layer, static_cast<uint8_t>(positive_mod(x, 16)),
        static_cast<uint8_t>(positive_mod(y, 16)), static_cast<uint8_t>(positive_mod(z, 16)),
        canonical, air());
    if (changed) {
        auto col = column({dimension, key.x, key.z});
        ++col->revision;
    }
    return changed;
}

size_t ChunkStore::apply_block_updates(int32_t dimension,
                                       const std::vector<BlockUpdate>& updates) {
    size_t changed = 0;
    for (const auto& u : updates) {
        if (set_block(dimension, u.x, u.y, u.z, u.runtime_id, u.layer)) ++changed;
    }
    return changed;
}

size_t ChunkStore::decode_column(const ChunkKey& key, int32_t base_sub_chunk_y,
                                 const uint8_t* data, size_t size,
                                 const BlockIdsResolver& ids, size_t* consumed_out) {
    DimensionRange range = dimension_range(key.dimension);
    WireReader reader(data, size);
    size_t installed = 0;
    for (int32_t i = 0; i < range.sub_chunk_count; ++i) {
        if (reader.at_end()) break;
        size_t before = reader.position();
        SubChunk section = SubChunk::read(reader, ids);
        if (reader.position() == before) break; // no progress: stop
        auto stored = std::make_shared<SubChunk>(std::move(section));
        install_section({key.dimension, key.x, base_sub_chunk_y + i, key.z}, stored);
        ++installed;
    }
    if (consumed_out) *consumed_out = reader.position();
    return installed;
}

} // namespace obsidian
