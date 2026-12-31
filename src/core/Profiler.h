#pragma once
#include <chrono>
#include <array>
#include <atomic>
#include <string_view>
#include <cstdint>

namespace obsidian {

struct ScopedTimer {
    const char* name;
    std::chrono::steady_clock::time_point start;
    explicit ScopedTimer(const char* n) : name(n), start(std::chrono::steady_clock::now()) {}
    ~ScopedTimer();
};

class Profiler {
public:
    static constexpr int MaxCounters = 48;
    struct Counter { std::string_view name; std::atomic<uint64_t> samples{0}; std::atomic<uint64_t> totalUs{0}; };
    static Counter& get(std::string_view name);
    static void record(std::string_view name, uint64_t microseconds);
    static void reset();
    static void dump();
private:
    static std::array<Counter, MaxCounters> counters_;
    static std::atomic<int> count_;
};

} // namespace obsidian
