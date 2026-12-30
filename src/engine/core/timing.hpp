#pragma once
#include <chrono>
#include <cstdint>

namespace obsidian {

inline double steady_now_seconds() {
    using namespace std::chrono;
    static const auto start = steady_clock::now();
    return duration_cast<duration<double>>(steady_clock::now() - start).count();
}

// Fixed-timestep accumulator for the 20 Hz simulation tick. Caps catch-up
// steps so a long frame cannot spiral the simulation.
class FixedTimestep {
public:
    explicit FixedTimestep(double tick_seconds = 1.0 / 20.0, int max_steps = 8)
        : tick_seconds_(tick_seconds), max_steps_(max_steps) {}
    // Returns how many whole ticks are due after advancing by delta_seconds.
    int advance(double delta_seconds) {
        accumulator_ += delta_seconds;
        int steps = 0;
        while (accumulator_ >= tick_seconds_ && steps < max_steps_) {
            accumulator_ -= tick_seconds_;
            ++steps;
            ++total_ticks_;
        }
        if (accumulator_ >= tick_seconds_) accumulator_ = 0.0; // drop backlog, note as dropped
        return steps;
    }
    double tick_seconds() const { return tick_seconds_; }
    double remainder() const { return accumulator_; }
    uint64_t total_ticks() const { return total_ticks_; }
    // Interpolation alpha in [0,1) for rendering between physics ticks.
    float alpha() const {
        return static_cast<float>(accumulator_ / tick_seconds_);
    }

private:
    double tick_seconds_;
    int max_steps_;
    double accumulator_ = 0.0;
    uint64_t total_ticks_ = 0;
};

} // namespace obsidian
