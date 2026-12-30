// =============================================================================
// OBSIDIAN - Generic object pool (mobile memory optimization)
// -----------------------------------------------------------------------------
// Pre-allocates and recycles fixed-size buffers so hot loops (vertex
// generation, entity state) avoid per-frame heap churn — the primary
// mobile/thermal cost. Free blocks are bucketed by size so a recycled
// block is only reused for the same request size.
// =============================================================================
#pragma once

#include <cstddef>
#include <map>
#include <vector>

namespace obsidian::gameplay::mobile {

template <typename T>
class ObjectPool {
public:
    explicit ObjectPool(size_t initialCapacity = 64) {
        capacity_ = initialCapacity;
        storage_.resize(capacity_);
    }

    // Acquire a buffer of `count` objects. Reuses a recycled block of the
    // same size first; grows the storage geometrically when exhausted.
    T* acquire(size_t count) {
        if (count == 0) return nullptr;
        if (count > capacity_) grow(count);
        auto& bucket = free_[count];
        if (!bucket.empty()) {
            T* p = bucket.back();
            bucket.pop_back();
            live_[count] = live_[count] + 1;
            return p;
        }
        T* p = storage_.data() + storageOffset_;
        storageOffset_ += count;
        live_[count] = live_[count] + 1;
        return p;
    }

    // Retire a buffer acquired with `count` objects.
    void release(T* p, size_t count) {
        if (!p || count == 0) return;
        auto it = live_.find(count);
        if (it != live_.end() && it->second > 0) --it->second;
        free_[count].push_back(p);
    }

    size_t capacity() const { return capacity_; }
    size_t live_blocks() const {
        size_t total = 0;
        for (const auto& [size, n] : live_) total += n;
        return total;
    }
    size_t free_blocks() const {
        size_t total = 0;
        for (const auto& [size, v] : free_) total += v.size();
        return total;
    }
    size_t total_allocated() const { return storage_.size() * sizeof(T); }

private:
    void grow(size_t need) {
        size_t newCap = capacity_ ? capacity_ : 64;
        while (newCap < need) newCap *= 2;
        capacity_ = newCap;
        storage_.resize(capacity_);
    }

    std::vector<T> storage_;
    size_t storageOffset_ = 0;
    size_t capacity_ = 0;
    std::map<size_t, size_t> live_;
    std::map<size_t, std::vector<T*>> free_;
};

} // namespace obsidian::gameplay::mobile
