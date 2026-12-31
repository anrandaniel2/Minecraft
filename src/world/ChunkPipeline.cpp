#include "world/ChunkPipeline.h"
#include "world/Lighting.h"
#include "core/Profiler.h"
#include "render/ChunkMesher.h"
#include "render/Atlas.h"
#include "core/Log.h"

#include <algorithm>
#include <thread>

namespace obsidian::world {

ChunkPipeline::ChunkPipeline(World& world, size_t decodeThreads)
    : world_(world),
      pool_(decodeThreads ? decodeThreads : std::max(2u, std::thread::hardware_concurrency())) {
    if (!mesher_) {
        // Default: build CPU vertices into raw bytes using the world's procedural atlas.
        // Renderer installs its own mesher callback so the MeshResult carries native vertices.
        static render::Atlas atlas;
        mesher_ = [this](int32_t x, int32_t z, uint32_t /*priority*/, MeshResult& res) {
            auto nb = world_.neighborhood(x, z);
            if (!nb.center) return;
            auto light = computeLighting(*nb.center, world_.registry(), nb.asNeighbors(), world_.skyBrightness());
            render::MeshData mesh;
            render::ChunkMesher::build(nb, &light, world_.registry(), atlas, mesh);
            res.opaqueCount = uint32_t(mesh.opaque.size());
            res.cutoutCount = uint32_t(mesh.cutout.size());
            res.translucentCount = uint32_t(mesh.translucent.size());
            res.vertexCount = res.opaqueCount + res.cutoutCount + res.translucentCount;
            res.vertexBytes.resize(size_t(res.vertexCount) * sizeof(render::Vertex));
            uint8_t* p = res.vertexBytes.data();
            auto copy = [&](const std::vector<render::Vertex>& v) {
                if (!v.empty()) { std::memcpy(p, v.data(), v.size() * sizeof(render::Vertex)); p += v.size() * sizeof(render::Vertex); }
            };
            copy(mesh.opaque); copy(mesh.cutout); copy(mesh.translucent);
        };
    }
}

ChunkPipeline::~ChunkPipeline() = default;

void ChunkPipeline::enqueueChunk(int32_t x, int32_t z, uint32_t priority,
                                 int32_t minSubChunkY, uint32_t subChunkCount,
                                 uint64_t hash, std::vector<uint8_t> payload) {
    int64_t key = chunkKey(x, z);
    {
        std::lock_guard lk(mu_);
        if (!scheduled_.insert(key).second) return;
    }
    pending_++;
    pool_.submit(int(priority), [this, job = Job{x, z, priority, minSubChunkY, subChunkCount, hash, std::move(payload), true}]() mutable {
        runJob(std::move(job));
    });
}

void ChunkPipeline::enqueueRemesh(int32_t x, int32_t z, uint32_t priority) {
    int64_t key = chunkKey(x, z);
    {
        std::lock_guard lk(mu_);
        if (!scheduled_.insert(key).second) return;
    }
    pending_++;
    pool_.submit(int(priority), [this, job = Job{x, z, priority, 0, 0, 0, {}, false}]() mutable {
        runJob(std::move(job));
    });
}

void ChunkPipeline::runJob(Job job) {
    ScopedTimer timer("ChunkPipeline::runJob");
    int64_t key = chunkKey(job.x, job.z);
    if (job.decode) {
        auto chunk = std::make_shared<Chunk>();
        PersistentBlockResolver resolver = [this](const nbt::Value& c) { return world_.registry().runtimeIdFor(c); };
        if (!decodeLevelChunk(job.x, job.z, job.minSubChunkY, job.subChunkCount, job.payload,
                              world_.registry().airRuntimeId(), *chunk, resolver)) {
            Log::warn("Chunk decode failed for " + std::to_string(job.x) + "," + std::to_string(job.z));
        } else {
            chunk->hash = job.hash;
            world_.putChunk(job.x, job.z, chunk);
        }
    }
    auto nb = world_.neighborhood(job.x, job.z);
    if (nb.center && mesher_) {
        MeshResult res;
        res.x = job.x; res.z = job.z;
        res.revision = 1;
        try {
            mesher_(job.x, job.z, job.priority, res);
            std::lock_guard lk(mu_);
            ready_.push_back(std::move(res));
            readyCount_++;
        } catch (const std::exception& e) {
            Log::warn("Chunk meshing failed: " + std::string(e.what()));
        }
    }
    {
        std::lock_guard lk(mu_);
        scheduled_.erase(key);
    }
    pending_--;
}

void ChunkPipeline::drainCompleted() {
    std::vector<MeshResult> batch;
    {
        std::lock_guard lk(mu_);
        batch.swap(ready_);
        readyCount_ = 0;
    }
    if (onMesh_) for (auto& r : batch) onMesh_(std::move(r));
}

void ChunkPipeline::clear() {
    pool_.stop();
    std::lock_guard lk(mu_);
    ready_.clear();
    scheduled_.clear();
}

} // namespace obsidian::world
