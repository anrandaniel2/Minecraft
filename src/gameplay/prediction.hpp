#pragma once
// Client-side movement prediction history. Every simulated tick stores
// (state, input); when a server correction arrives for tick T, the
// corrected state replaces T and all later inputs are replayed, which
// is the same rewind/replay contract the reference simulator exposes.
#include <cstdint>
#include <deque>
#include <optional>

#include "player_physics.hpp"

namespace obsidian {

struct HistoryEntry {
    uint64_t tick = 0;
    PlayerState state_after;
    MovementInput input; // input that produced state_after
};

class PredictionHistory {
public:
    explicit PredictionHistory(size_t capacity = 128) : capacity_(capacity == 0 ? 1 : capacity) {}

    void record(const PlayerState& state_after, const MovementInput& input) {
        history_.push_back({state_after.tick, state_after, input});
        while (history_.size() > capacity_) history_.pop_front();
    }
    std::optional<HistoryEntry> at(uint64_t tick) const {
        for (const auto& e : history_)
            if (e.tick == tick) return e;
        return std::nullopt;
    }
    std::optional<uint64_t> oldest_tick() const {
        if (history_.empty()) return std::nullopt;
        return history_.front().tick;
    }
    size_t size() const { return history_.size(); }

    // Replaces the state at `tick` with the server-corrected state and
    // re-simulates every later recorded input. Returns the replayed
    // current state, or nullopt when the tick is no longer retained.
    std::optional<PlayerState> rewind_and_replay(uint64_t tick, const PlayerState& corrected,
                                                 const CollisionWorld& world) {
        auto it = find_index(tick);
        if (!it) return std::nullopt;
        size_t start = *it;
        history_[start].state_after = corrected;
        PlayerSimulator simulator;
        PlayerState current = corrected;
        for (size_t i = start + 1; i < history_.size(); ++i) {
            simulator.tick(current, history_[i].input, world);
            history_[i].state_after = current;
        }
        return current;
    }

    // Distance between a predicted state and a server correction.
    static double mispredict_distance(const PlayerState& predicted,
                                      const PlayerState& corrected) {
        return (predicted.position - corrected.position).length();
    }

private:
    std::optional<size_t> find_index(uint64_t tick) const {
        for (size_t i = 0; i < history_.size(); ++i)
            if (history_[i].tick == tick) return i;
        return std::nullopt;
    }
    size_t capacity_;
    std::deque<HistoryEntry> history_;
};

} // namespace obsidian
