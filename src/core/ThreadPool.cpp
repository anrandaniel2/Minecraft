#include "core/ThreadPool.h"

namespace obsidian {
ThreadPool::ThreadPool(size_t threads, size_t maxQueued) : maxQueued_(maxQueued) {
    if (threads == 0) threads = 1;
    for (size_t i = 0; i < threads; ++i) threads_.emplace_back([this] { worker(); });
}
ThreadPool::~ThreadPool() { stop(); }
void ThreadPool::stop() {
    {
        std::lock_guard g(mu_);
        if (stopped_) return;
        stopped_ = true;
    }
    cv_.notify_all();
    for (auto& t : threads_) if (t.joinable()) t.join();
}
bool ThreadPool::submit(int priority, std::function<void()> fn) {
    std::lock_guard g(mu_);
    if (stopped_ || queue_.size() >= maxQueued_) return false;
    queue_.push({priority, nextSeq_++, std::move(fn)});
    cv_.notify_one();
    return true;
}
size_t ThreadPool::queued() const { std::lock_guard g(mu_); return queue_.size(); }
void ThreadPool::worker() {
    for (;;) {
        Task t;
        {
            std::unique_lock lk(mu_);
            cv_.wait(lk, [&] { return stopped_ || !queue_.empty(); });
            if (stopped_ && queue_.empty()) return;
            t = std::move(const_cast<Task&>(queue_.top()));
            queue_.pop();
            active_.fetch_add(1);
        }
        try { t.fn(); } catch (...) {}
        active_.fetch_sub(1);
    }
}
} // namespace obsidian
