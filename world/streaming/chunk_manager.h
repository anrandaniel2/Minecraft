// =============================================================================
// OBSIDIAN - Chunk manager (resident chunk store + world view)
// -----------------------------------------------------------------------------
// Owns the set of loaded ChunkColumns, exposes thread-safe access, and provides
// the IWorldView gameplay / meshing / lighting query against the live world.
// A bounded request queue implements streaming back-pressure so decode/mesh work
// never runs unbounded (critical for stable mobile frame times).
// =============================================================================
#pragma once

#include "world/streaming/world_view.h"
#include "world/lighting/light_propagator.h"
#include "world/chunks/chunk_column.h"
#include "world/blocks/block_registry.h"
#include "engine/threading/thread_pool.h"

#include <unordered_map>
#include <shared_mutex>
#include <vector>
#include <cstdint>

namespace obsidian::world {

class ChunkManager : public ILightWorld {
public:
    ChunkManager() = default;

    // --- Column lifecycle ----------------------------------------------------
    ChunkColumn* column(int cx, int cz) {
        std::shared_lock<std::shared_mutex> g(mtx_);
        auto it = columns_.find(chunk_key(cx, cz));
        return it == columns_.end() ? nullptr : &it->second;
    }
    const ChunkColumn* column(int cx, int cz) const {
        std::shared_lock<std::shared_mutex> g(mtx_);
        auto it = columns_.find(chunk_key(cx, cz));
        return it == columns_.end() ? nullptr : &it->second;
    }

    // Get or create an (Absent) column so decode can populate it in place.
    ChunkColumn& get_or_create(int cx, int cz) {
        std::unique_lock<std::shared_mutex> g(mtx_);
        auto key = chunk_key(cx, cz);
        auto it = columns_.find(key);
        if (it != columns_.end()) return it->second;
        ChunkColumn& c = columns_[key];
        c.set_pos({cx, cz});
        c.set_residency(ChunkResidency::Requested);
        return c;
    }

    void unload(int cx, int cz) {
        std::unique_lock<std::shared_mutex> g(mtx_);
        columns_.erase(chunk_key(cx, cz));
    }

    size_t resident_count() const {
        std::shared_lock<std::shared_mutex> g(mtx_);
        return columns_.size();
    }

    // --- Streaming request queue (bounded) -----------------------------------
    void request_chunk(int cx, int cz) { requests_.push({cx, cz}); }
    bool try_pop_request(ChunkPos& out) { return requests_.try_pop(out); }
    size_t pending_requests() const { return requests_.size(); }

    // --- IWorldView ----------------------------------------------------------
    uint32_t block(int wx, int wy, int wz) const override {
        const ChunkColumn* c = column(world_to_chunk(wx), world_to_chunk(wz));
        if (!c) return 0;
        return c->block_at(wx, wy, wz);
    }
    const BlockDef* block_def(int wx, int wy, int wz) const override {
        return BlockRegistry::instance().byId(block(wx, wy, wz));
    }
    bool is_solid(int wx, int wy, int wz) const override {
        const BlockDef* d = block_def(wx, wy, wz);
        return d && d->solid && !d->liquid && !d->air;
    }
    bool is_transparent(int wx, int wy, int wz) const override {
        const BlockDef* d = block_def(wx, wy, wz);
        return !d || d->air || !d->opaque;
    }
    uint8_t sky_light(int wx, int wy, int wz) const override {
        const ChunkColumn* c = column(world_to_chunk(wx), world_to_chunk(wz));
        return c ? c->sky_light_at(wx, wy, wz) : 15;
    }
    uint8_t block_light(int wx, int wy, int wz) const override {
        const ChunkColumn* c = column(world_to_chunk(wx), world_to_chunk(wz));
        return c ? c->block_light_at(wx, wy, wz) : 0;
    }
    uint32_t biome(int wx, int wy, int wz) const override {
        const ChunkColumn* c = column(world_to_chunk(wx), world_to_chunk(wz));
        return c ? c->biome_at(wx, wy, wz) : 0;
    }
    bool waterlogged(int wx, int wy, int wz) const override {
        const ChunkColumn* c = column(world_to_chunk(wx), world_to_chunk(wz));
        if (!c) return false;
        int sy = world_y_to_section(wy);
        if (sy < 0 || sy >= SECTION_COUNT) return false;
        return c->section(sy).waterlogged((uint32_t)world_to_local(wx),
                                          (uint32_t)world_to_local(wy),
                                          (uint32_t)world_to_local(wz));
    }

    // --- ILightWorld ---------------------------------------------------------
    void set_sky_light(int wx, int wy, int wz, uint8_t level) override {
        if (ChunkColumn* c = column(world_to_chunk(wx), world_to_chunk(wz)))
            c->set_sky_light_at(wx, wy, wz, level);
    }
    void set_block_light(int wx, int wy, int wz, uint8_t level) override {
        if (ChunkColumn* c = column(world_to_chunk(wx), world_to_chunk(wz)))
            c->set_block_light_at(wx, wy, wz, level);
    }
    bool has_chunk_at(int wx, int wz) const override {
        return column(world_to_chunk(wx), world_to_chunk(wz)) != nullptr;
    }

private:
    mutable std::shared_mutex mtx_;
    std::unordered_map<uint64_t, ChunkColumn> columns_;
    threading::MPMCQueue<ChunkPos> requests_{1024};
};

} // namespace obsidian::world
