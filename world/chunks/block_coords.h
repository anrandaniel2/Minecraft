// =============================================================================
// OBSIDIAN - Block / chunk / section coordinate math
// =============================================================================
#pragma once

#include "engine/core/math/math_utils.h"
#include <cstdint>

namespace obsidian::world {

// A chunk column coordinate (world-aligned, in chunk units).
struct ChunkPos {
    int x = 0, z = 0;
    bool operator==(const ChunkPos& o) const { return x == o.x && z == o.z; }
};

// 64-bit key for chunk maps (stable hashing / ordering).
inline uint64_t chunk_key(int cx, int cz) {
    return ((uint64_t)(uint32_t)(cx) << 32) | (uint32_t)(cz);
}

// Section (sub-chunk) Y index and world block-Y bounds.
constexpr int SECTION_SIZE = 16;
constexpr int MIN_SECTION_Y = -4;   // Bedrock world extends below 0
constexpr int MAX_SECTION_Y = 20;   // generous upper bound for a client
constexpr int SECTION_COUNT = MAX_SECTION_Y - MIN_SECTION_Y + 1;

// Convert a world block X/Z to its chunk coordinate (floor division).
inline int world_to_chunk(int world) { return math::floor_div(world, SECTION_SIZE); }
inline int world_to_local(int world) { return math::floor_mod(world, SECTION_SIZE); }

// Convert world block Y to a section index and local Y.
inline int world_y_to_section(int wy) {
    return math::floor_div(wy, SECTION_SIZE) - MIN_SECTION_Y;
}
inline int section_to_world_y(int sectionIdx) {
    return (sectionIdx + MIN_SECTION_Y) * SECTION_SIZE;
}

} // namespace obsidian::world

// Hash for ChunkPos keys in unordered containers.
template <> struct std::hash<obsidian::world::ChunkPos> {
    size_t operator()(const obsidian::world::ChunkPos& p) const noexcept {
        return (size_t)obsidian::world::chunk_key(p.x, p.z);
    }
};
