#pragma once
#include <condition_variable>
#include <functional>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>
#include <cstdint>
#include <atomic>

namespace obsidian {

// Bounded, priority-ordered worker pool. Lower priority value runs first.
class ThreadPool {
public:
    struct Task {
        int priority;
        uint64_t sequence;
        std::function<void()> fn;
        bool operator<(const Task& o) const {
            if (priority != o.priority) return priority > o.priority; // min-heap by priority
            return sequence > o.sequence;                            // FIFO within priority
        }
    };
    explicit ThreadPool(size_t threads, size_t maxQueued = 2048);
    ~ThreadPool();
    bool submit(int priority, std::function<void()> fn);
    size_t queued() const;
    size_t active() const { return active_.load(); }
    void stop();
private:
    void worker();
    mutable std::mutex mu_;
    std::condition_variable cv_;
    std::priority_queue<Task> queue_;
    std::vector<std::thread> threads_;
    size_t maxQueued_;
    uint64_t nextSeq_ = 0;
    std::atomic<size_t> active_{0};
    bool stopped_ = false;
};

} // namespace obsidian
