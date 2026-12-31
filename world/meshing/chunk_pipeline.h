// =============================================================================
// OBSIDIAN - Chunk meshing pipeline (async, bounded, prioritized)
// -----------------------------------------------------------------------------
// Drives the resident->meshed transition: each update() scans chunks around the
// camera, submits mesh jobs for resident-but-unmeshed sections to the engine
// thread pool (bounded in-flight budget), publishes finished meshes under a
// mutex, and evicts meshes for chunks outside the view distance.
// =============================================================================
#pragma once

#include "world/streaming/chunk_manager.h"
#include "world/meshing/terrain_vertex.h"
#include "engine/threading/thread_pool.h"
#include <atomic>
#include <cstdint>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace obsidian::world {

// One column's published mesh set: per-section SectionMesh + world origin.
struct ColumnMesh {
    int cx = 0, cz = 0;
    int lowestSectionY = MIN_SECTION_Y; // world Y of section index 0
    std::vector<SectionMesh> sections;  // indexed by section index
    uint64_t version = 0;               // bumped on republication
};

class ChunkMeshPipeline {
public:
    ChunkMeshPipeline(ChunkManager& world, threading::ThreadPool& pool,
                      int viewDistanceChunks = 8);

    // Scan/prioritize/submit/evict. Call once per frame; cheap when nothing
    // changed. Returns number of jobs newly submitted this call.
    int update(int camChunkX, int camChunkZ);

    // Published mesh access (renderer-side). Returns nullptr if not meshed.
    const ColumnMesh* published(int cx, int cz) const;

    size_t published_count() const;

    // Block until all in-flight mesh jobs complete (for clean shutdown).
    void wait_idle();
    size_t in_flight() const { return inFlight_.load(); }
    uint64_t revision() const { return revision_.load(); }

    // Tuning knobs (mobile-aware defaults).
    void set_max_in_flight(size_t n) { maxInFlight_ = n; }
    void set_view_distance(int d) { viewDistance_ = d; }
    int view_distance() const { return viewDistance_; }

private:
    void submit_column(int cx, int cz);
    void evict_far(int camChunkX, int camChunkZ);

    ChunkManager& world_;
    threading::ThreadPool& pool_;
    int viewDistance_;
    size_t maxInFlight_ = 4;              // bounded for thermal/memory safety
    std::atomic<size_t> inFlight_{0};
    std::atomic<uint64_t> revision_{0};
    mutable std::mutex meshesMtx_;
    std::unordered_map<uint64_t, ColumnMesh> meshes_; // key: packed (cx,cz)
    uint64_t lastFrameSubmitted_ = 0;
};

} // namespace obsidian::world
