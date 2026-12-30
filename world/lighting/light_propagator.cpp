// OBSIDIAN - Voxel lighting propagation implementation.
#include "world/lighting/light_propagator.h"
#include "world/blocks/block_registry.h"
#include "world/chunks/block_coords.h"

#include <algorithm>
#include <cstring>

namespace obsidian::world {
namespace {

constexpr int kDx[6] = {1, -1, 0, 0, 0, 0};
constexpr int kDy[6] = {0, 0, 1, -1, 0, 0};
constexpr int kDz[6] = {0, 0, 0, 0, 1, -1};

// Attenuation entering a neighbor block. Opaque blocks do not receive light.
uint8_t attenuation(const BlockDef* def) {
    if (!def || def->opaque || def->lightOpacity >= 15) return 0;
    return def->liquid ? 2 : 1;
}

} // namespace

void LightPropagator::enqueue(std::vector<Node>& q, size_t& head,
                              int x, int y, int z, uint8_t level) {
    if (level == 0 || q.size() - head >= kMaxQueue) return;
    q.push_back({x, y, z, level});
}

void LightPropagator::propagate_sky(int x0, int z0, int x1, int z1) {
    auto& reg = BlockRegistry::instance();
    std::vector<Node> q;
    q.reserve(8192);
    size_t head = 0;
    const int topY = (MAX_SECTION_Y + 1) * SECTION_SIZE - 1;
    const int yMin = MIN_SECTION_Y * SECTION_SIZE;

    // Pass 1: vertical sky columns — full daylight until the first
    // light-blocking block, then darkness below (fixed by BFS in pass 3).
    for (int x = x0; x <= x1; ++x) {
        for (int z = z0; z <= z1; ++z) {
            if (!world_.has_chunk_at(x, z)) continue;
            for (int y = topY; y >= yMin; --y) {
                const BlockDef* d = reg.byId(world_.block(x, y, z));
                if (d && d->opaque && d->lightOpacity >= 15) {
                    world_.set_sky_light(x, y, z, 0);
                    break;
                }
                world_.set_sky_light(x, y, z, 15);
            }
        }
    }

    // Pass 2: seed the BFS from the boundary of full-sky cells — every fully
    // lit cell with a dimmer neighbor. This handles overhangs, cave mouths and
    // cross-chunk shadow edges without enqueuing the whole sky.
    for (int x = x0; x <= x1; ++x) {
        for (int z = z0; z <= z1; ++z) {
            if (!world_.has_chunk_at(x, z)) continue;
            for (int y = topY; y >= yMin; --y) {
                if (world_.sky_light(x, y, z) < 15) continue;
                bool boundary = false;
                for (int k = 0; k < 6 && !boundary; ++k) {
                    int nx = x + kDx[k], ny = y + kDy[k], nz = z + kDz[k];
                    if (!world_.has_chunk_at(nx, nz)) continue;
                    if (world_.sky_light(nx, ny, nz) < 15) boundary = true;
                }
                if (boundary) enqueue(q, head, x, y, z, 15);
            }
        }
    }

    // Pass 3: BFS flood-fill, decaying by 1 per transparent block, into caves,
    // under overhangs, and across chunk boundaries.
    while (head < q.size()) {
        Node n = q[head++];
        if (n.level <= 1) continue;
        uint8_t lv = (uint8_t)(n.level - 1);
        for (int k = 0; k < 6; ++k) {
            int nx = n.x + kDx[k], ny = n.y + kDy[k], nz = n.z + kDz[k];
            if (!world_.has_chunk_at(nx, nz)) continue;
            const BlockDef* d = reg.byId(world_.block(nx, ny, nz));
            if (attenuation(d) == 0) continue;
            if (lv <= world_.sky_light(nx, ny, nz)) continue;
            world_.set_sky_light(nx, ny, nz, lv);
            enqueue(q, head, nx, ny, nz, lv);
        }
    }
}

void LightPropagator::propagate_blocks(int x0, int z0, int x1, int z1) {
    auto& reg = BlockRegistry::instance();
    std::vector<Node> q;
    q.reserve(4096);
    size_t head = 0;
    const int yMin = MIN_SECTION_Y * SECTION_SIZE;
    const int yMax = (MAX_SECTION_Y + 1) * SECTION_SIZE - 1;

    // Clear existing block light and seed emissive blocks.
    for (int x = x0; x <= x1; ++x) {
        for (int z = z0; z <= z1; ++z) {
            if (!world_.has_chunk_at(x, z)) continue;
            for (int y = yMin; y <= yMax; ++y) {
                const BlockDef* d = reg.byId(world_.block(x, y, z));
                uint8_t emit = d ? d->lightEmission : 0;
                world_.set_block_light(x, y, z, emit);
                if (emit > 0) enqueue(q, head, x, y, z, emit);
            }
        }
    }

    // BFS emission decay.
    while (head < q.size()) {
        Node n = q[head++];
        if (n.level <= 1) continue;
        uint8_t next = (uint8_t)(n.level - 1);
        for (int k = 0; k < 6; ++k) {
            int nx = n.x + kDx[k], ny = n.y + kDy[k], nz = n.z + kDz[k];
            if (ny < yMin || ny > yMax || !world_.has_chunk_at(nx, nz)) continue;
            const BlockDef* d = reg.byId(world_.block(nx, ny, nz));
            uint8_t att = attenuation(d);
            if (att == 0) continue;
            uint8_t lv = (uint8_t)(next + 1 > att ? next + 1 - att : 0);
            if (lv <= world_.block_light(nx, ny, nz)) continue;
            world_.set_block_light(nx, ny, nz, lv);
            enqueue(q, head, nx, ny, nz, lv);
        }
    }
}

void LightPropagator::propagate_column(int chunkX, int chunkZ) {
    int x0 = chunkX * SECTION_SIZE, z0 = chunkZ * SECTION_SIZE;
    propagate_sky(x0, z0, x0 + 15, z0 + 15);
    propagate_blocks(x0, z0, x0 + 15, z0 + 15);
}

void LightPropagator::propagate_region(int cx0, int cz0, int cx1, int cz1) {
    int x0 = cx0 * SECTION_SIZE, z0 = cz0 * SECTION_SIZE;
    int x1 = (cx1 + 1) * SECTION_SIZE - 1, z1 = (cz1 + 1) * SECTION_SIZE - 1;
    propagate_sky(x0, z0, x1, z1);
    propagate_blocks(x0, z0, x1, z1);
}

} // namespace obsidian::world
