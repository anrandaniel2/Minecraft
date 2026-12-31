#include "world/world.h"

#include <cmath>

namespace obsidian {

World::World(WorldOptions options) : options_(std::move(options)) {}

void World::set_options(WorldOptions options) {
    std::lock_guard lock(mutex_);
    options_ = std::move(options);
    chunks_.clear();
    ++revision_;
}

std::shared_ptr<Chunk> World::get_chunk(const ChunkKey& key) const {
    std::lock_guard lock(mutex_);
    const auto it = chunks_.find(key);
    return it == chunks_.end() ? nullptr : it->second;
}

std::shared_ptr<Chunk> World::ensure_chunk(const ChunkKey& key) {
    if (auto existing = get_chunk(key)) return existing;
    TerrainGenerator generator(options_);
    auto chunk = std::make_shared<Chunk>(generator.generate_chunk(key));
    put_chunk(chunk);
    return chunk;
}

void World::put_chunk(std::shared_ptr<Chunk> chunk) {
    if (!chunk) return;
    std::lock_guard lock(mutex_);
    chunks_[chunk->key()] = std::move(chunk);
    ++revision_;
}

void World::remove_chunk(const ChunkKey& key) {
    std::lock_guard lock(mutex_);
    if (chunks_.erase(key)) ++revision_;
}

void World::clear() {
    std::lock_guard lock(mutex_);
    chunks_.clear();
    ++revision_;
}

std::vector<ChunkKey> World::chunk_keys() const {
    std::lock_guard lock(mutex_);
    std::vector<ChunkKey> result;
    result.reserve(chunks_.size());
    for (const auto& [key, chunk] : chunks_) result.push_back(key);
    return result;
}

std::size_t World::chunk_count() const {
    std::lock_guard lock(mutex_);
    return chunks_.size();
}

std::size_t World::retained_bytes() const {
    std::lock_guard lock(mutex_);
    std::size_t total = 0;
    for (const auto& [key, chunk] : chunks_) total += chunk->retained_bytes();
    return total;
}

ChunkKey World::chunk_key_for(int x, int z) const {
    return {options_.dimension, floor_div(x, 16), floor_div(z, 16)};
}

std::uint32_t World::get_block(int x, int y, int z) const {
    const auto key = chunk_key_for(x, z);
    std::shared_ptr<Chunk> chunk;
    {
        std::lock_guard lock(mutex_);
        const auto it = chunks_.find(key);
        if (it == chunks_.end()) return 0;
        chunk = it->second;
    }
    return chunk->get_block(x, y, z);
}

bool World::set_block(int x, int y, int z, std::uint32_t runtime_id) {
    const auto key = chunk_key_for(x, z);
    std::shared_ptr<Chunk> chunk = ensure_chunk(key);
    if (!chunk->set_block(x, y, z, runtime_id)) return false;
    std::lock_guard lock(mutex_);
    ++revision_;
    ++edit_revision_;
    return true;
}

} // namespace obsidian
