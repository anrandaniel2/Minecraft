#pragma once
// Bump arena for per-job scratch (mesh builders, decode temporaries).
// Allocations are freed wholesale by reset()/destruction; individual frees
// are intentionally unsupported (documented contract for callers).
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

namespace obsidian {

class Arena {
public:
    explicit Arena(size_t block_bytes = 1u << 20) : block_bytes_(block_bytes) {}
    Arena(const Arena&) = delete;
    Arena& operator=(const Arena&) = delete;

    void* allocate(size_t bytes, size_t align = alignof(void*)) {
        if (bytes == 0) bytes = 1;
        if (align == 0) align = 1;
        size_t padding = (align - (current_offset_ % align)) % align;
        size_t needed = padding + bytes;
        if (blocks_.empty() || current_offset_ + needed > block_sizes_.back()) {
            size_t block_size = std::max(block_bytes_, needed);
            blocks_.push_back(std::make_unique<uint8_t[]>(block_size));
            block_sizes_.push_back(block_size);
            current_offset_ = 0;
            padding = (align - (current_offset_ % align)) % align;
            needed = padding + bytes;
        }
        void* ptr = blocks_.back().get() + current_offset_ + padding;
        current_offset_ += needed;
        used_ += needed;
        return ptr;
    }

    template <typename T>
    T* allocate_array(size_t count) {
        return static_cast<T*>(allocate(count * sizeof(T), alignof(T)));
    }

    void reset() {
        blocks_.clear();
        block_sizes_.clear();
        current_offset_ = 0;
        used_ = 0;
    }
    size_t used_bytes() const { return used_; }
    size_t block_count() const { return blocks_.size(); }

private:
    size_t block_bytes_;
    std::vector<std::unique_ptr<uint8_t[]>> blocks_;
    std::vector<size_t> block_sizes_;
    size_t current_offset_ = 0;
    size_t used_ = 0;
};

} // namespace obsidian
