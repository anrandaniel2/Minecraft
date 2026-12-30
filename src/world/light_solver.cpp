#include "light_solver.hpp"

#include "chunk_store.hpp"

#include <queue>
#include <unordered_map>

namespace obsidian {
namespace {

struct CellHash {
    size_t operator()(const IVec3& p) const noexcept {
        size_t h = std::hash<int32_t>{}(p.x + 0x9e3779b9);
        h ^= std::hash<int32_t>{}(p.y + (h << 6) + (h >> 2));
        h ^= std::hash<int32_t>{}(p.z + (h << 6) + (h >> 2));
        return h;
    }
};

} // namespace

LightSolveStats solve_light_region(ChunkStore& store, int32_t dimension, IVec3 min_block,
                                   IVec3 max_block) {
    LightSolveStats stats;
    const BlockRegistry& reg = store.registry();
    auto in_region = [&](IVec3 p) {
        return p.x >= min_block.x && p.x <= max_block.x && p.y >= min_block.y &&
               p.y <= max_block.y && p.z >= min_block.z && p.z <= max_block.z;
    };
    auto opacity_of = [&](IVec3 p) -> uint8_t {
        uint32_t id = store.block_at(dimension, p);
        return reg.def(id).light_opacity;
    };

    // Two independent BFS channels (sky, block). Values live in maps
    // seeded with region-boundary conditions.
    struct Entry { IVec3 pos; uint8_t value; };
    std::unordered_map<IVec3, uint8_t, CellHash> sky_values;
    std::unordered_map<IVec3, uint8_t, CellHash> block_values;
    std::queue<Entry> sky_queue, block_queue;

    // Sky seeds: cells whose column above (within region) is free of
    // opaque cells receive 15 at the first non-opaque cell, attenuation
    // by opacity below.
    for (int32_t x = min_block.x; x <= max_block.x; ++x) {
        for (int32_t z = min_block.z; z <= max_block.z; ++z) {
            uint8_t incident = 15;
            for (int32_t y = max_block.y; y >= min_block.y; --y) {
                IVec3 p{x, y, z};
                uint8_t opacity = opacity_of(p);
                if (opacity >= 15) {
                    incident = 0;
                    sky_values[p] = 0;
                    continue;
                }
                uint8_t value = incident <= opacity ? 0 : static_cast<uint8_t>(incident - opacity);
                if (opacity == 15) value = 0;
                auto it = sky_values.find(p);
                if (it == sky_values.end() || value > it->second) {
                    sky_values[p] = value;
                    sky_queue.push({p, value});
                }
                incident = value;
                if (value == 0) break;
            }
        }
    }
    // Block seeds: emitters.
    for (int32_t x = min_block.x; x <= max_block.x; ++x)
        for (int32_t y = min_block.y; y <= max_block.y; ++y)
            for (int32_t z = min_block.z; z <= max_block.z; ++z) {
                IVec3 p{x, y, z};
                uint8_t emission = reg.def(store.block_at(dimension, p)).light_emission;
                if (emission > 0) {
                    block_values[p] = emission;
                    block_queue.push({p, emission});
                }
            }

    auto propagate = [&](std::queue<Entry>& queue, std::unordered_map<IVec3, uint8_t, CellHash>& values) {
        static const int offsets[6][3] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
        while (!queue.empty()) {
            Entry current = queue.front();
            queue.pop();
            ++stats.cells_visited;
            if (current.value <= 1) continue;
            for (auto& o : offsets) {
                IVec3 next{current.pos.x + o[0], current.pos.y + o[1], current.pos.z + o[2]};
                if (!in_region(next)) continue;
                uint8_t opacity = opacity_of(next);
                if (opacity >= 15) continue;
                uint8_t step = opacity == 0 ? 1 : opacity;
                if (current.value <= step) continue;
                uint8_t candidate = static_cast<uint8_t>(current.value - step);
                auto it = values.find(next);
                if (it == values.end() || candidate > it->second) {
                    values[next] = candidate;
                    queue.push({next, candidate});
                }
            }
        }
    };
    propagate(sky_queue, sky_values);
    propagate(block_queue, block_values);

    // Write back. Cells above the region top are not seeded here unless
    // the region includes them; callers grow the region by one section.
    for (int32_t x = min_block.x; x <= max_block.x; ++x)
        for (int32_t y = min_block.y; y <= max_block.y; ++y)
            for (int32_t z = min_block.z; z <= max_block.z; ++z) {
                IVec3 p{x, y, z};
                uint8_t sky = sky_values.count(p) ? sky_values[p] : 0;
                uint8_t block = block_values.count(p) ? block_values[p] : 0;
                bool changed_sky = store.set_light_at(dimension, x, y, z, true, sky);
                bool changed_block = store.set_light_at(dimension, x, y, z, false, block);
                if (changed_sky || changed_block) ++stats.cells_changed;
            }
    return stats;
}

} // namespace obsidian
