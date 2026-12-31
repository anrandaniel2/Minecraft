#include "world/World.h"

namespace obsidian::world {

void World::reset() {
    std::unique_lock lk(mu_);
    chunks_.clear();
}

void World::putChunk(int32_t x, int32_t z, std::shared_ptr<const Chunk> chunk) {
    std::unique_lock lk(mu_);
    ChunkRecord& rec = chunks_[chunkKey(x, z)];
    rec.chunk = std::move(chunk);
    rec.revision++;
    rec.needsLight = true;
    rec.needsMesh = true;
}

void World::removeChunk(int32_t x, int32_t z) {
    std::unique_lock lk(mu_);
    chunks_.erase(chunkKey(x, z));
}

std::shared_ptr<const Chunk> World::chunk(int32_t x, int32_t z) const {
    std::shared_lock lk(mu_);
    auto it = chunks_.find(chunkKey(x, z));
    return it == chunks_.end() ? nullptr : it->second.chunk;
}

std::shared_ptr<const LightData> World::light(int32_t x, int32_t z) const {
    std::shared_lock lk(mu_);
    auto it = chunks_.find(chunkKey(x, z));
    return it == chunks_.end() ? nullptr : it->second.light;
}

void World::setLight(int32_t x, int32_t z, std::shared_ptr<const LightData> light) {
    std::unique_lock lk(mu_);
    auto it = chunks_.find(chunkKey(x, z));
    if (it == chunks_.end()) return;
    it->second.light = std::move(light);
    it->second.needsLight = false;
    it->second.needsMesh = true;
}

void World::clearMeshFlag(int32_t x, int32_t z) {
    std::unique_lock lk(mu_);
    auto it = chunks_.find(chunkKey(x, z));
    if (it != chunks_.end()) it->second.needsMesh = false;
}

uint32_t World::blockAt(int32_t wx, int32_t wy, int32_t wz) const {
    auto c = chunk(wx >> 4, wz >> 4);
    if (!c) return registry_.airRuntimeId();
    int sy = wy >> 4;
    if (sy < c->minSubChunkY || size_t(sy - c->minSubChunkY) >= c->subChunks.size()) return registry_.airRuntimeId();
    const SubChunk* sc = c->subChunkAt(sy);
    return sc ? sc->block(uint8_t(wx & 15), uint8_t(wy & 15), uint8_t(wz & 15)) : registry_.airRuntimeId();
}

void World::setBlock(int32_t wx, int32_t wy, int32_t wz, uint32_t runtimeId, uint8_t layer) {
    int32_t cx = wx >> 4, cz = wz >> 4;
    std::unique_lock lk(mu_);
    auto it = chunks_.find(chunkKey(cx, cz));
    if (it == chunks_.end()) return;
    auto old = it->second.chunk;
    if (!old) return;
    int sy = wy >> 4;
    int slot = sy - old->minSubChunkY;
    if (slot < 0 || size_t(slot) >= old->subChunks.size()) return;
    auto copy = std::make_shared<Chunk>(*old);
    auto sc = std::make_shared<SubChunk>();
    if (old->subChunks[slot]) *sc = *old->subChunks[slot];
    else { sc->version = 9; sc->yIndex = int8_t(sy); }
    sc->setBlock(uint8_t(wx & 15), uint8_t(wy & 15), uint8_t(wz & 15), runtimeId, layer);
    copy->subChunks[slot] = std::move(sc);
    it->second.chunk = std::move(copy);
    it->second.revision++;
    it->second.needsLight = true;
    it->second.needsMesh = true;
    // Neighbors along chunk borders also need remeshing.
    int lx = wx & 15, lz = wz & 15;
    if (lx == 0) { auto n = chunks_.find(chunkKey(cx - 1, cz)); if (n != chunks_.end()) n->second.needsMesh = true; }
    if (lx == 15) { auto n = chunks_.find(chunkKey(cx + 1, cz)); if (n != chunks_.end()) n->second.needsMesh = true; }
    if (lz == 0) { auto n = chunks_.find(chunkKey(cx, cz - 1)); if (n != chunks_.end()) n->second.needsMesh = true; }
    if (lz == 15) { auto n = chunks_.find(chunkKey(cx, cz + 1)); if (n != chunks_.end()) n->second.needsMesh = true; }
}

size_t World::chunkCount() const {
    std::shared_lock lk(mu_);
    return chunks_.size();
}

std::vector<std::pair<int32_t, int32_t>> World::chunkCoords() const {
    std::shared_lock lk(mu_);
    std::vector<std::pair<int32_t, int32_t>> out;
    out.reserve(chunks_.size());
    for (auto& [k, v] : chunks_) {
        if (v.chunk) out.emplace_back(v.chunk->x, v.chunk->z);
    }
    return out;
}

World::Neighborhood World::neighborhood(int32_t x, int32_t z) const {
    std::shared_lock lk(mu_);
    auto get = [&](int32_t cx, int32_t cz) -> std::shared_ptr<const Chunk> {
        auto it = chunks_.find(chunkKey(cx, cz));
        return it == chunks_.end() ? nullptr : it->second.chunk;
    };
    return {get(x, z), get(x - 1, z), get(x + 1, z), get(x, z - 1), get(x, z + 1)};
}

} // namespace obsidian::world
