// =============================================================================
// OBSIDIAN - Memory arenas & pool allocators
// -----------------------------------------------------------------------------
// Low-allocation-frequency primitives used by the chunk pipeline, meshing and
// per-frame scratch work. These are explicit, non-garbage-collected allocators
// that the engine owns and lifetime-manages. Avoids per-block / per-frame
// heap churn which is fatal for mobile frame pacing.
// =============================================================================
#pragma once

#include <cstdint>
#include <cstddef>
#include <cstring>
#include <vector>
#include <new>
#include <mutex>

namespace obsidian::mem {

// Bump-pointer arena over a fixed buffer. Never frees individual allocations;
// call reset() to bulk-recycle. Ideal for per-chunk / per-frame scratch memory.
class LinearArena {
public:
    explicit LinearArena(size_t capacity)
        : buf_(new std::byte[capacity]), cap_(capacity), off_(0) {}

    ~LinearArena() { delete[] buf_; }

    void* alloc(size_t size, size_t align = alignof(std::max_align_t)) {
        uintptr_t raw = reinterpret_cast<uintptr_t>(buf_ + off_);
        uintptr_t aligned = (raw + (align - 1)) & ~(uintptr_t)(align - 1);
        size_t pad = aligned - raw;
        if (off_ + pad + size > cap_) return nullptr; // out of memory
        off_ += pad + size;
        return reinterpret_cast<void*>(aligned);
    }

    template <typename T, typename... Args>
    T* construct(Args&&... args) {
        void* p = alloc(sizeof(T), alignof(T));
        if (!p) return nullptr;
        return new (p) T(static_cast<Args&&>(args)...);
    }

    void reset() { off_ = 0; }

    size_t used() const { return off_; }
    size_t capacity() const { return cap_; }

private:
    std::byte* buf_;
    size_t cap_;
    size_t off_;
};

// Fixed-capacity pool of POD-ish blocks of one size. Free-list based,
// O(1) alloc/free. Used for short-lived render jobs and entity scratch.
template <typename T>
class PoolAllocator {
public:
    explicit PoolAllocator(size_t capacity) : capacity_(capacity) {
        blocks_.resize(capacity);
        free_.reserve(capacity);
        for (size_t i = capacity; i-- > 0; ) free_.push_back(&blocks_[i]);
    }

    T* allocate() {
        std::lock_guard<std::mutex> g(mtx_);
        if (free_.empty()) return nullptr;
        T* b = free_.back();
        free_.pop_back();
        return b;
    }

    void deallocate(T* b) {
        std::lock_guard<std::mutex> g(mtx_);
        free_.push_back(b);
    }

    size_t available() const { std::lock_guard<std::mutex> g(mtx_); return free_.size(); }
    size_t capacity() const { return capacity_; }

private:
    std::vector<T> blocks_;
    std::vector<T*> free_;
    size_t capacity_ = 0;
    mutable std::mutex mtx_;
};

// Per-frame scratch: a linear arena that is reset every frame. Wraps a
// LinearArena and provides typed allocation helpers.
class Scratch {
public:
    explicit Scratch(size_t capacity) : arena_(capacity) {}
    template <typename T> T* alloc(size_t count = 1) {
        return static_cast<T*>(arena_.alloc(sizeof(T) * count, alignof(T)));
    }
    void reset() { arena_.reset(); }
    size_t used() const { return arena_.used(); }
private:
    LinearArena arena_;
};

} // namespace obsidian::mem
