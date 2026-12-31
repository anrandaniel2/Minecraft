#pragma once

#include "generation/generator.h"
#include "world/chunk.h"

#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace obsidian {

class World {
public:
    explicit World(WorldOptions options = {});
    const WorldOptions& options() const { return options_; }
    void set_options(WorldOptions options);

    std::shared_ptr<Chunk> get_chunk(const ChunkKey& key) const;
    std::shared_ptr<Chunk> ensure_chunk(const ChunkKey& key);
    void put_chunk(std::shared_ptr<Chunk> chunk);
    void remove_chunk(const ChunkKey& key);
    void clear();
    std::vector<ChunkKey> chunk_keys() const;
    std::size_t chunk_count() const;
    std::size_t retained_bytes() const;
    std::uint64_t revision() const { return revision_; }
    std::uint64_t edit_revision() const { return edit_revision_; }

    std::uint32_t get_block(int x, int y, int z) const;
    std::uint32_t get_block(const BlockPos& position) const { return get_block(position.x, position.y, position.z); }
    bool set_block(int x, int y, int z, std::uint32_t runtime_id);
    bool set_block(const BlockPos& position, std::uint32_t runtime_id) {
        return set_block(position.x, position.y, position.z, runtime_id);
    }
    ChunkKey chunk_key_for(int x, int z) const;

private:
    WorldOptions options_;
    mutable std::mutex mutex_;
    std::map<ChunkKey, std::shared_ptr<Chunk>> chunks_;
    std::uint64_t revision_ = 0;
    std::uint64_t edit_revision_ = 0;
};

} // namespace obsidian
