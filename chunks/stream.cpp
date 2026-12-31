#include "chunks/stream.h"

#include <algorithm>
#include <cmath>

namespace obsidian {

ChunkStream::ChunkStream(World& world, TerrainGenerator generator, std::size_t worker_count)
    : world_(world), generator_(std::move(generator)),
      worker_count_(std::max<std::size_t>(1, worker_count)) {}

ChunkStream::~ChunkStream() { stop(); }

void ChunkStream::start() {
    std::lock_guard lock(mutex_);
    if (running_) return;
    running_ = true;
    workers_.reserve(worker_count_);
    for (std::size_t i = 0; i < worker_count_; ++i) workers_.emplace_back([this] { worker_loop(); });
}

void ChunkStream::stop() {
    {
        std::lock_guard lock(mutex_);
        if (!running_ && workers_.empty()) return;
        running_ = false;
    }
    condition_.notify_all();
    for (auto& worker : workers_) if (worker.joinable()) worker.join();
    workers_.clear();
    std::lock_guard lock(mutex_);
    jobs_.clear();
    scheduled_.clear();
    in_flight_.clear();
    completed_.clear();
}

void ChunkStream::set_view(const Vec3& center, int radius) {
    std::lock_guard lock(mutex_);
    center_ = center;
    radius_ = std::clamp(radius, 2, 32);
    schedule_locked();
    condition_.notify_all();
}

void ChunkStream::set_generator(const TerrainGenerator& generator) {
    std::lock_guard lock(mutex_);
    generator_ = generator;
}

void ChunkStream::schedule_locked() {
    if (!running_) return;
    for (int dx = -radius_; dx <= radius_; ++dx) {
        for (int dz = -radius_; dz <= radius_; ++dz) {
            if (dx * dx + dz * dz > radius_ * radius_ + radius_) continue;
            const ChunkKey key{world_.options().dimension,
                               floor_div(static_cast<int>(std::floor(center_.x)), 16) + dx,
                               floor_div(static_cast<int>(std::floor(center_.z)), 16) + dz};
            if (world_.get_chunk(key) || scheduled_.count(key)) continue;
            scheduled_.insert(key);
            jobs_.push_back(key);
        }
    }
    const auto center_chunk_x = floor_div(static_cast<int>(std::floor(center_.x)), 16);
    const auto center_chunk_z = floor_div(static_cast<int>(std::floor(center_.z)), 16);
    std::sort(jobs_.begin(), jobs_.end(), [&](const ChunkKey& a, const ChunkKey& b) {
        const auto da = (a.x - center_chunk_x) * (a.x - center_chunk_x) +
                        (a.z - center_chunk_z) * (a.z - center_chunk_z);
        const auto db = (b.x - center_chunk_x) * (b.x - center_chunk_x) +
                        (b.z - center_chunk_z) * (b.z - center_chunk_z);
        return da < db;
    });
}

void ChunkStream::worker_loop() {
    for (;;) {
        ChunkKey key;
        {
            std::unique_lock lock(mutex_);
            condition_.wait(lock, [&] { return !running_ || !jobs_.empty(); });
            if (!running_) return;
            key = jobs_.front();
            jobs_.pop_front();
            in_flight_.insert(key);
        }
        auto chunk = std::make_shared<Chunk>(generator_.generate_chunk(key));
        {
            std::lock_guard lock(mutex_);
            completed_[key] = std::move(chunk);
            in_flight_.erase(key);
            scheduled_.erase(key);
            ++stats_.generated;
        }
        condition_.notify_all();
    }
}

void ChunkStream::poll() {
    std::lock_guard lock(mutex_);
    for (auto it = completed_.begin(); it != completed_.end();) {
        world_.put_chunk(it->second);
        ++stats_.completed;
        it = completed_.erase(it);
    }
    const auto center_x = floor_div(static_cast<int>(std::floor(center_.x)), 16);
    const auto center_z = floor_div(static_cast<int>(std::floor(center_.z)), 16);
    const auto keep = radius_ + 2;
    for (const auto& key : world_.chunk_keys()) {
        if (key.dimension != world_.options().dimension) continue;
        if (std::abs(key.x - center_x) > keep || std::abs(key.z - center_z) > keep) {
            world_.remove_chunk(key);
            ++stats_.unloaded;
        }
    }
    schedule_locked();
}

StreamStats ChunkStream::stats() const {
    std::lock_guard lock(mutex_);
    auto result = stats_;
    result.queued = jobs_.size();
    result.in_flight = in_flight_.size();
    return result;
}

bool ChunkStream::running() const {
    std::lock_guard lock(mutex_);
    return running_;
}

} // namespace obsidian
