// =============================================================================
// OBSIDIAN - Thread pool & parallel dispatch
// -----------------------------------------------------------------------------
// Bounded work-queue thread pool used by the chunk pipeline (decode, mesh),
// light propagation and async asset compilation. Provides submit(), a parallel
// for-range helper, and a simple MPMC queue reused by streaming back-pressure.
// =============================================================================
#pragma once

#include <vector>
#include <thread>
#include <functional>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <queue>
#include <future>
#include <algorithm>
#include <cstddef>

namespace obsidian::threading {

// Multi-producer / multi-consumer queue with bounded capacity.
// Used for chunk decode/mesh work lists with back-pressure.
template <typename T>
class MPMCQueue {
public:
    explicit MPMCQueue(size_t cap) : cap_(cap) {}

    bool try_push(T item) {
        std::unique_lock<std::mutex> lk(mtx_);
        if (items_.size() >= cap_) return false;
        items_.push(std::move(item));
        lk.unlock();
        cv_.notify_one();
        return true;
    }

    void push(T item) {
        std::unique_lock<std::mutex> lk(mtx_);
        cv_not_full_.wait(lk, [&]{ return items_.size() < cap_; });
        items_.push(std::move(item));
        lk.unlock();
        cv_.notify_one();
    }

    bool try_pop(T& out) {
        std::unique_lock<std::mutex> lk(mtx_);
        if (items_.empty()) return false;
        out = std::move(items_.front());
        items_.pop();
        lk.unlock();
        cv_not_full_.notify_one();
        return true;
    }

    void pop(T& out) {
        std::unique_lock<std::mutex> lk(mtx_);
        cv_.wait(lk, [&]{ return !items_.empty(); });
        out = std::move(items_.front());
        items_.pop();
        lk.unlock();
        cv_not_full_.notify_one();
    }

    size_t size() const { std::lock_guard<std::mutex> lk(mtx_); return items_.size(); }
    bool empty() const { std::lock_guard<std::mutex> lk(mtx_); return items_.empty(); }

private:
    mutable std::mutex mtx_;
    std::condition_variable cv_;
    std::condition_variable cv_not_full_;
    std::queue<T> items_;
    size_t cap_;
};

class ThreadPool {
public:
    explicit ThreadPool(size_t workers = 0) {
        if (workers == 0) {
            unsigned hw = std::thread::hardware_concurrency();
            workers = hw > 0 ? hw : 4;
        }
        workers_ = workers;
        stop_.store(false);
        for (size_t i = 0; i < workers; ++i)
            threads_.emplace_back([this]{ worker_loop(); });
    }

    ~ThreadPool() {
        {
            std::lock_guard<std::mutex> lk(mtx_);
            while (!queue_.empty()) queue_.pop(); // discard pending jobs
        }
        stop_.store(true);
        cv_.notify_all();
        for (auto& t : threads_) if (t.joinable()) t.join();
    }

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    template <typename F>
    auto submit(F&& f) -> std::future<decltype(f())> {
        using R = decltype(f());
        auto task = std::make_shared<std::packaged_task<R()>>(std::forward<F>(f));
        std::future<R> fut = task->get_future();
        {
            std::unique_lock<std::mutex> lk(mtx_);
            queue_.emplace([task](){ (*task)(); });
        }
        cv_.notify_one();
        return fut;
    }

    // Parallel for over [0, count). Each invocation runs `body(i)` on a worker.
    template <typename F>
    void parallel_for(size_t count, F&& body) {
        if (count == 0) return;
        if (count == 1) { body(0); return; }
        std::atomic<size_t> idx{0};
        std::vector<std::future<void>> futs;
        futs.reserve(workers_);
        // Use the pool's workers by issuing balanced chunks.
        auto chunk = [&]() {
            for (;;) {
                size_t i = idx.fetch_add(1);
                if (i >= count) return;
                body(i);
            }
        };
        // Run directly on pool threads: submit N tasks.
        for (size_t w = 0; w < workers_ && w < count; ++w)
            futs.push_back(submit(chunk));
        for (auto& f : futs) f.get();
    }

    size_t workers() const { return workers_; }

private:
    void worker_loop() {
        for (;;) {
            std::function<void()> job;
            {
                std::unique_lock<std::mutex> lk(mtx_);
                cv_.wait(lk, [&]{ return stop_.load() || !queue_.empty(); });
                if (stop_.load() && queue_.empty()) return;
                job = std::move(queue_.front());
                queue_.pop();
            }
            if (job) job();
        }
    }

    size_t workers_ = 0;
    std::vector<std::thread> threads_;
    std::queue<std::function<void()>> queue_;
    std::mutex mtx_;
    std::condition_variable cv_;
    std::atomic<bool> stop_{false};
};

} // namespace obsidian::threading
