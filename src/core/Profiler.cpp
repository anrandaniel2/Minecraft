#include "core/Profiler.h"
#include "core/Log.h"

namespace obsidian {
std::array<Profiler::Counter, Profiler::MaxCounters> Profiler::counters_{};
std::atomic<int> Profiler::count_{0};

Profiler::Counter& Profiler::get(std::string_view name) {
    for (int i = 0; i < count_.load(std::memory_order_relaxed); ++i)
        if (counters_[i].name == name) return counters_[i];
    int idx = count_.fetch_add(1, std::memory_order_relaxed);
    if (idx < MaxCounters) {
        counters_[idx].name = name;
        return counters_[idx];
    }
    count_.store(MaxCounters, std::memory_order_relaxed);
    return counters_[MaxCounters - 1];
}
void Profiler::record(std::string_view name, uint64_t us) {
    auto& c = get(name);
    c.totalUs.fetch_add(us, std::memory_order_relaxed);
    c.samples.fetch_add(1, std::memory_order_relaxed);
}
void Profiler::reset() {
    int n = count_.load();
    for (int i = 0; i < n; ++i) { counters_[i].samples = 0; counters_[i].totalUs = 0; }
}
void Profiler::dump() {
    int n = count_.load();
    for (int i = 0; i < n; ++i) {
        auto& c = counters_[i];
        uint64_t s = c.samples.load(), u = c.totalUs.load();
        if (s) Log::info(std::string(c.name) + ": " + std::to_string(s) + " calls, avg " +
                         std::to_string(u / s) + " us, total " + std::to_string(u / 1000) + " ms");
    }
}

ScopedTimer::~ScopedTimer() {
    auto us = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - start).count();
    Profiler::record(name, static_cast<uint64_t>(us));
}

} // namespace obsidian
