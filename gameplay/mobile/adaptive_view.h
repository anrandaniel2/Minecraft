// =============================================================================
// OBSIDIAN - Adaptive performance controller (mobile optimization)
// -----------------------------------------------------------------------------
// Monitors frame times and autonomously tunes the render workload to hold a
// target frame rate on slower (mobile/thermal-constrained) hardware:
//   - raises/lowers the chunk view distance,
//   - adjusts the meshing in-flight budget,
//   - switches the max LOD tier.
// Hysteresis bands prevent oscillation between adjacent settings.
// =============================================================================
#pragma once

#include <cstddef>
#include <cstdint>

namespace obsidian::gameplay::mobile {

struct AdaptiveConfig {
    int minViewDistance = 3;      // chunks
    int maxViewDistance = 16;     // chunks
    int defaultViewDistance = 8;
    size_t minInFlight = 1;
    size_t maxInFlight = 8;
    size_t defaultInFlight = 4;
    double targetFrameMs = 16.67; // 60fps
    double lowFrameMs = 22.0;     // below -> reduce quality
    double highFrameMs = 14.0;    // above -> raise quality
    int samples = 60;             // frame-time window
};

struct AdaptiveState {
    int viewDistance = 8;
    size_t inFlight = 4;
    bool qualityReduced = false;
};

class AdaptiveController {
public:
    explicit AdaptiveController(AdaptiveConfig cfg = {});

    // Feed one frame time in milliseconds. Returns the (possibly new)
    // recommended state. No change until the window average crosses a
    // hysteresis threshold.
    AdaptiveState on_frame(double frameMs);

    // Force a setting (e.g. after a user change).
    void set_view_distance(int d);
    void set_in_flight(size_t n);

    const AdaptiveState& state() const { return state_; }
    const AdaptiveConfig& config() const { return cfg_; }

    // Reset the frame-time window.
    void reset();

private:
    AdaptiveConfig cfg_;
    AdaptiveState state_;
    int ringPos_ = 0;
    bool windowFull_ = false;
    double window_[256]{};
    bool reduced_ = false; // hysteresis latch
};

} // namespace obsidian::gameplay::mobile
