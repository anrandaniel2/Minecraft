// OBSIDIAN - Chunk meshing pipeline implementation.
#include "world/meshing/chunk_pipeline.h"
#include "world/meshing/section_mesher.h"

#include <algorithm>
#include <cmath>
#include <thread>
#include <chrono>

namespace obsidian::world {
namespace {
inline uint64_t pack(int cx, int cz) {
    return (uint64_t)(uint32_t)cx << 32 | (uint32_t)cz;
}
} // namespace

ChunkMeshPipeline::ChunkMeshPipeline(ChunkManager& world, threading::ThreadPool& pool,
                                     int viewDistanceChunks)
    : world_(world), pool_(pool), viewDistance_(viewDistanceChunks) {}

int ChunkMeshPipeline::update(int camChunkX, int camChunkZ) {
    // Collect candidate columns within view distance, nearest-first.
    struct Cand { int cx, cz; int distSq; };
    std::vector<Cand> cands;
    cands.reserve((size_t)(2 * viewDistance_ + 1) * (2 * viewDistance_ + 1));
    for (int dz = -viewDistance_; dz <= viewDistance_; ++dz) {
        for (int dx = -viewDistance_; dx <= viewDistance_; ++dx) {
            int dSq = dx * dx + dz * dz;
            if (dSq > viewDistance_ * viewDistance_ + viewDistance_) continue;
            cands.push_back({camChunkX + dx, camChunkZ + dz, dSq});
        }
    }
    std::sort(cands.begin(), cands.end(),
              [](const Cand& a, const Cand& b) { return a.distSq < b.distSq; });

    int submitted = 0;
    for (const auto& c : cands) {
        ChunkColumn* col = world_.column(c.cx, c.cz);
        if (!col) continue;
        col->touch(lastFrameSubmitted_++);
        if (col->residency() != ChunkResidency::Resident) continue;
        if (inFlight_.load() >= maxInFlight_) break; // bounded budget
        submit_column(c.cx, c.cz);
        ++submitted;
    }
    evict_far(camChunkX, camChunkZ);
    return submitted;
}

void ChunkMeshPipeline::submit_column(int cx, int cz) {
    // Reserve budget before queuing to keep the bound exact.
    size_t expected = inFlight_.fetch_add(1);
    if (expected >= maxInFlight_) {
        inFlight_.fetch_sub(1);
        return;
    }
    ChunkColumn* col = world_.column(cx, cz);
    if (!col || col->residency() != ChunkResidency::Resident) {
        inFlight_.fetch_sub(1);
        return;
    }
    col->set_residency(ChunkResidency::Requested); // "meshing in progress" slot
    auto jobFut = pool_.submit([this, cx, cz]() {
        SectionMesher mesher(world_);
        auto mesh = std::make_shared<ColumnMesh>();
        mesh->cx = cx;
        mesh->cz = cz;
        mesh->lowestSectionY = MIN_SECTION_Y;
        mesh->sections.resize(SECTION_COUNT);
        for (int s = 0; s < SECTION_COUNT; ++s)
            mesher.mesh_section(cx, cz, s, mesh->sections[s]);
        {
            std::lock_guard<std::mutex> g(meshesMtx_);
            ColumnMesh& slot = meshes_[pack(cx, cz)];
            mesh->version = (slot.version ? slot.version : 0) + 1;
            slot = *mesh;
        }
        revision_.fetch_add(1);
        if (ChunkColumn* c = world_.column(cx, cz))
            c->set_residency(ChunkResidency::Meshed);
        inFlight_.fetch_sub(1);
    });
    (void)jobFut;
}

void ChunkMeshPipeline::evict_far(int camChunkX, int camChunkZ) {
    double limit = (viewDistance_ + 2.0) * (viewDistance_ + 2.0);
    std::lock_guard<std::mutex> g(meshesMtx_);
    for (auto it = meshes_.begin(); it != meshes_.end();) {
        int cx = (int)(int32_t)(it->first >> 32);
        int cz = (int)(int32_t)(it->first & 0xFFFFFFFFu);
        double dx = cx - camChunkX, dz = cz - camChunkZ;
        if (dx * dx + dz * dz > limit)
            it = meshes_.erase(it);
        else
            ++it;
    }
}

void ChunkMeshPipeline::wait_idle() {
    while (inFlight_.load() != 0)
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
}

const ColumnMesh* ChunkMeshPipeline::published(int cx, int cz) const {
    std::lock_guard<std::mutex> g(meshesMtx_);
    auto it = meshes_.find(pack(cx, cz));
    return it == meshes_.end() ? nullptr : &it->second;
}

size_t ChunkMeshPipeline::published_count() const {
    std::lock_guard<std::mutex> g(meshesMtx_);
    return meshes_.size();
}

} // namespace obsidian::world
