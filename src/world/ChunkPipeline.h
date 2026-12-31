#pragma once
#include "world/World.h"
#include "core/ThreadPool.h"
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <unordered_set>

namespace obsidian::world {

struct MeshResult {
    int32_t x = 0, z = 0;
    uint32_t revision = 0;
    // Vulkan-ready CPU mesh buffers produced on a worker thread.
    std::vector<uint8_t> vertexBytes;
    uint32_t vertexCount = 0;
    uint32_t opaqueCount = 0;
    uint32_t cutoutCount = 0;
    uint32_t translucentCount = 0;
};

class ChunkPipeline {
public:
    using OnMesh = std::function<void(MeshResult&&)>;
    explicit ChunkPipeline(World& world, size_t decodeThreads = 0);
    ~ChunkPipeline();

    void setMesher(std::function<void(int32_t, int32_t, uint32_t, MeshResult&)> fn) {
        mesher_ = std::move(fn);
    }
    void setOnMesh(OnMesh fn) { onMesh_ = std::move(fn); }

    void enqueueChunk(int32_t x, int32_t z, uint32_t priority,
                      int32_t minSubChunkY, uint32_t subChunkCount,
                      uint64_t hash, std::vector<uint8_t> payload);
    void enqueueRemesh(int32_t x, int32_t z, uint32_t priority = 50);
    void drainCompleted();
    void clear();

    size_t pending() const { return pending_.load(); }
    size_t completed() const { return readyCount_.load(); }

private:
    struct Job {
        int32_t x, z;
        uint32_t priority;
        int32_t minSubChunkY;
        uint32_t subChunkCount;
        uint64_t hash;
        std::vector<uint8_t> payload;
        bool decode;
    };
    void runJob(Job job);

    World& world_;
    ThreadPool pool_;
    std::function<void(int32_t, int32_t, uint32_t, MeshResult&)> mesher_;
    OnMesh onMesh_;
    std::mutex mu_;
    std::vector<MeshResult> ready_;
    std::unordered_set<int64_t> scheduled_;
    std::atomic<size_t> pending_{0};
    std::atomic<size_t> readyCount_{0};
};

} // namespace obsidian::world
