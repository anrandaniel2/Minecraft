// =============================================================================
// OBSIDIAN - Timing, clocks and frame-rate instrumentation
// =============================================================================
#pragma once

#include <chrono>
#include <cstdint>
#include <cmath>

namespace obsidian::timing {

// Monotonic steady clock wrapper (seconds, double precision).
class Clock {
public:
    using rep = std::chrono::steady_clock::time_point;
    static double now() {
        auto t = std::chrono::steady_clock::now().time_since_epoch();
        return std::chrono::duration<double>(t).count();
    }
    static uint64_t now_ms() {
        auto t = std::chrono::steady_clock::now().time_since_epoch();
        return (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(t).count();
    }
};

// Rolling frame timer used by the main loop. Tracks raw dt, smoothed dt, FPS
// and 1% low (worst 1% of frame times). The 1% low is the headline mobile
// metric, so it is computed exactly rather than approximated.
class FrameTimer {
public:
    void begin_frame() { frame_start_ = Clock::now(); }

    // Call once per frame with the accumulated work done since begin_frame().
    void end_frame() {
        double now = Clock::now();
        double dt = now - frame_start_;
        if (dt < 1e-6) dt = 1e-6;
        record_frame(dt);
    }

    // Feed a synthetic frame time (seconds). Used by headless simulation and
    // by deterministic tests, so the 1% low can be validated without real time.
    void record_frame(double dt) {
        if (dt < 1e-6) dt = 1e-6;
        dt_ = dt;
        smoothed_ = smoothed_ == 0.0 ? dt : (smoothed_ * 0.9 + dt * 0.1);
        hist_[hist_pos_] = dt;
        hist_pos_ = (hist_pos_ + 1) % hist_.size();
        if (hist_count_ < hist_.size()) ++hist_count_;
        ++frames_since_report_;
        accum_ += dt;
        if (accum_ >= 0.5) {
            fps_ = frames_since_report_ / accum_;
            frames_since_report_ = 0;
            accum_ = 0.0;
        }
    }

    double dt() const { return dt_; }
    double smoothed_dt() const { return smoothed_; }
    double fps() const { return fps_; }

    // 1% low FPS: sort the rolling history and take the 1st percentile frame
    // time, inverted. Returns FPS figure (higher = better). Only valid samples
    // are considered, so an under-filled history does not skew the result.
    double fps_1pct_low() const {
        size_t n = hist_count_;
        if (n == 0) return 0.0;
        std::vector<double> sorted(hist_.begin(), hist_.begin() + n);
        std::sort(sorted.begin(), sorted.end());
        double p = sorted[(size_t)(n * 0.99)];
        return p > 1e-6 ? (1.0 / p) : 0.0;
    }

    double max_frame_ms() const {
        double m = 0;
        for (size_t i = 0; i < hist_count_; ++i) m = std::max(m, hist_[i]);
        return m * 1000.0;
    }

private:
    double frame_start_ = 0;
    double dt_ = 0;
    double smoothed_ = 0;
    double fps_ = 0;
    double accum_ = 0;
    uint64_t frames_since_report_ = 0;
    static constexpr size_t HIST = 256;
    std::vector<double> hist_ = std::vector<double>(HIST, 0.0);
    size_t hist_pos_ = 0;
    size_t hist_count_ = 0;
};

} // namespace obsidian::timing
