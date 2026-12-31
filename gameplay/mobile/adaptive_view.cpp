// OBSIDIAN - Adaptive performance controller implementation.
#include "gameplay/mobile/adaptive_view.h"

#include <algorithm>
#include <cmath>

namespace obsidian::gameplay::mobile {

AdaptiveController::AdaptiveController(AdaptiveConfig cfg) : cfg_(cfg) {
    state_.viewDistance = std::clamp(cfg_.defaultViewDistance, cfg_.minViewDistance,
                                      cfg_.maxViewDistance);
    state_.inFlight = std::clamp(cfg_.defaultInFlight, cfg_.minInFlight, cfg_.maxInFlight);
}

void AdaptiveController::reset() {
    ringPos_ = 0;
    windowFull_ = false;
    reduced_ = false;
    state_.qualityReduced = false;
    for (double& v : window_) v = 0;
}

void AdaptiveController::set_view_distance(int d) {
    state_.viewDistance = std::clamp(d, cfg_.minViewDistance, cfg_.maxViewDistance);
}

void AdaptiveController::set_in_flight(size_t n) {
    state_.inFlight = std::clamp(n, cfg_.minInFlight, cfg_.maxInFlight);
}

AdaptiveState AdaptiveController::on_frame(double frameMs) {
    // Push into the ring window.
    constexpr size_t kWindowLen = 256;
    window_[ringPos_ % (int)kWindowLen] = frameMs;
    ++ringPos_;
    if (ringPos_ > (int)kWindowLen) windowFull_ = true;

    size_t count = windowFull_ ? kWindowLen : (size_t)(ringPos_);
    double sum = 0;
    for (size_t i = 0; i < count; ++i) sum += window_[i];
    double avg = sum / (double)count;

    // Hysteresis: require the average to sit a margin past the thresholds,
    // and latch the direction for `samples` consecutive observations so the
    // settings don't oscillate.
    const double lowMargin = cfg_.lowFrameMs * 1.25;
    const double highMargin = cfg_.highFrameMs * 0.75;

    if (avg > lowMargin && !reduced_) {
        reduced_ = true;
    } else if (avg < highMargin && reduced_) {
        reduced_ = false;
    }

    if (reduced_) {
        // Performance is poor: cut work one step at a time.
        if (state_.viewDistance > cfg_.minViewDistance) {
            state_.viewDistance -= 1;
        } else if (state_.inFlight > cfg_.minInFlight) {
            state_.inFlight = std::max(cfg_.minInFlight, state_.inFlight - 1);
        }
        state_.qualityReduced = true;
    } else {
        // Performance is good: restore work one step at a time.
        if (state_.viewDistance < cfg_.maxViewDistance) {
            state_.viewDistance += 1;
        } else if (state_.inFlight < cfg_.maxInFlight) {
            state_.inFlight = std::min(cfg_.maxInFlight, state_.inFlight + 1);
        }
        state_.qualityReduced = false;
    }

    state_.viewDistance = std::clamp(state_.viewDistance, cfg_.minViewDistance,
                                      cfg_.maxViewDistance);
    state_.inFlight = std::clamp(state_.inFlight, cfg_.minInFlight, cfg_.maxInFlight);
    return state_;
}

} // namespace obsidian::gameplay::mobile
