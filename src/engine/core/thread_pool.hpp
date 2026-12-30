#pragma once
// Bounded worker pool used for chunk decode/meshing. Submissions never grow
// without bound: when the queue is full submit() returns false so callers
// can apply backpressure (the reference pipeline bounds in-flight results
// the same way). parallel_for() is a join-style helper for section meshing.
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace obsidian {

class ThreadPool {
public:
    explicit ThreadPool(size_t workers = 0, size_t queue_capacity = 4096)
        : capacity_(queue_capacity == 0 ? 1 : queue_capacity) {
        if (workers == 0) {
            unsigned hc = std::thread::hardware_concurrency();
            workers = hc == 0 ? 4 : std::max(1u, hc - 1); // leave one core for main/sim
        }
        workers_.reserve(workers);
        for (size_t i = 0; i < workers; ++i)
            workers_.emplace_back([this] { worker_loop(); });
    }
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;
    ~ThreadPool() { shutdown(); }

    size_t worker_count() const { return workers_.size(); }
    size_t pending() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return queue_.size();
    }
    uint64_t completed() const { return completed_.load(std::memory_order_relaxed); }

    // Returns false (task dropped) if the bounded queue is full.
    bool submit(std::function<void()> task) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stopping_ || queue_.size() >= capacity_) return false;
            queue_.push_back(std::move(task));
        }
        cv_.notify_one();
        return true;
    }

    // Runs fn(i) for i in [0, count) across workers and waits for completion.
    // Falls back to inline execution if the pool is saturated so progress is
    // always guaranteed.
    void parallel_for(size_t count, const std::function<void(size_t)>& fn) {
        if (count == 0) return;
        std::atomic<size_t> remaining{count};
        std::mutex done_mutex;
        std::condition_variable done_cv;
        size_t submitted = 0;
        for (size_t i = 0; i < count; ++i) {
            auto task = [&fn, &remaining, &done_mutex, &done_cv, i] {
                fn(i);
                if (remaining.fetch_sub(1, std::memory_order_acq_rel) == 1) {
                    std::lock_guard<std::mutex> lock(done_mutex);
                    done_cv.notify_all();
                }
            };
            if (submit(task)) {
                ++submitted;
            } else {
                task(); // inline: never lose work
            }
        }
        std::unique_lock<std::mutex> lock(done_mutex);
        done_cv.wait(lock, [&] { return remaining.load(std::memory_order_acquire) == 0; });
    }

    void wait_idle() {
        std::unique_lock<std::mutex> lock(mutex_);
        idle_cv_.wait(lock, [&] { return queue_.empty() && active_ == 0; });
    }

    void shutdown() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stopping_) return;
            stopping_ = true;
        }
        cv_.notify_all();
        for (auto& t : workers_)
            if (t.joinable()) t.join();
        workers_.clear();
    }

private:
    void worker_loop() {
        while (true) {
            std::function<void()> task;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                cv_.wait(lock, [&] { return stopping_ || !queue_.empty(); });
                if (queue_.empty()) {
                    if (stopping_) return;
                    continue;
                }
                task = std::move(queue_.front());
                queue_.pop_front();
                ++active_;
            }
            task();
            completed_.fetch_add(1, std::memory_order_relaxed);
            {
                std::lock_guard<std::mutex> lock(mutex_);
                --active_;
                if (queue_.empty() && active_ == 0) idle_cv_.notify_all();
            }
        }
    }

    std::vector<std::thread> workers_;
    std::deque<std::function<void()>> queue_;
    size_t capacity_;
    bool stopping_ = false;
    size_t active_ = 0;
    std::atomic<uint64_t> completed_{0};
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::condition_variable idle_cv_;
};

} // namespace obsidian
