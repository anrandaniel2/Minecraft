#pragma once

#include "engine/math.h"
#include "generation/generator.h"
#include "world/world.h"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

namespace obsidian {

struct StreamStats {
    std::size_t queued = 0;
    std::size_t in_flight = 0;
    std::size_t completed = 0;
    std::size_t generated = 0;
    std::size_t unloaded = 0;
};

class ChunkStream {
public:
    ChunkStream(World& world, TerrainGenerator generator, std::size_t worker_count = 2);
    ~ChunkStream();
    ChunkStream(const ChunkStream&) = delete;
    ChunkStream& operator=(const ChunkStream&) = delete;

    void start();
    void stop();
    void set_view(const Vec3& center, int radius);
    void set_generator(const TerrainGenerator& generator);
    void poll();
    StreamStats stats() const;
    bool running() const;

private:
    void worker_loop();
    void schedule_locked();

    World& world_;
    TerrainGenerator generator_;
    std::size_t worker_count_;
    mutable std::mutex mutex_;
    std::condition_variable condition_;
    std::vector<std::thread> workers_;
    std::deque<ChunkKey> jobs_;
    std::set<ChunkKey> scheduled_;
    std::set<ChunkKey> in_flight_;
    std::map<ChunkKey, std::shared_ptr<Chunk>> completed_;
    Vec3 center_;
    int radius_ = 6;
    bool running_ = false;
    StreamStats stats_;
};

} // namespace obsidian
