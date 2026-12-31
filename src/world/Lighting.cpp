#include "world/Lighting.h"
#include <algorithm>
#include <queue>

namespace obsidian::world {
namespace {

constexpr int kNeighbors[6][3] = {
    {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}
};

uint32_t blockAtWorld(const Chunk& c, const NeighborChunks& n, int wx, int wy, int wz,
                      const BlockRegistry& reg) {
    int lx = wx - c.x * 16;
    int lz = wz - c.z * 16;
    const Chunk* target = &c;
    if (lx < 0) { target = n.west; lx += 16; }
    else if (lx >= 16) { target = n.east; lx -= 16; }
    if (lz < 0) { target = n.north; lz += 16; }
    else if (lz >= 16) { target = n.south; lz -= 16; }
    if (!target) return 0;
    int sy = wy >> 4;
    if (sy < target->minSubChunkY || size_t(sy - target->minSubChunkY) >= target->subChunks.size()) return 0;
    const SubChunk* sc = target->subChunkAt(sy);
    if (!sc) return 0;
    return sc->block(uint8_t(lx), uint8_t(wy & 15), uint8_t(lz));
}

} // namespace

LightData computeLighting(const Chunk& chunk, const BlockRegistry& registry,
                          const NeighborChunks& neighbors, float skyBrightness) {
    LightData out;
    out.minY = chunk.minSubChunkY * 16;
    out.height = int(chunk.subChunks.size()) * 16;
    if (out.height <= 0) return out;
    size_t cells = size_t(16 * 16) * size_t(out.height);
    out.sky.assign((cells + 1) / 2, 0);
    out.block.assign((cells + 1) / 2, 0);

    auto index = [&](int x, int y, int z) -> size_t {
        return size_t((x * 16 + z) * out.height + (y - out.minY));
    };
    auto inside = [&](int x, int y, int z) {
        return x >= 0 && x < 16 && z >= 0 && z < 16 && y >= out.minY && y < out.minY + out.height;
    };
    auto localRuntime = [&](int x, int y, int z) -> uint32_t {
        const SubChunk* sc = chunk.subChunkAt(y >> 4);
        return sc ? sc->block(uint8_t(x), uint8_t(y & 15), uint8_t(z)) : registry.airRuntimeId();
    };
    auto opacity = [&](int x, int y, int z) -> int {
        if (!inside(x, y, z)) {
            const BlockInfo& bi = registry.info(blockAtWorld(chunk, neighbors,
                chunk.x * 16 + x, y, chunk.z * 16 + z, registry));
            return bi.opaque ? 15 : 0;
        }
        const BlockInfo& bi = registry.info(localRuntime(x, y, z));
        if (bi.shape == BlockShape::Liquid) return 2;
        if (bi.shape == BlockShape::Glass || bi.shape == BlockShape::Cross) return 1;
        return bi.opaque ? 15 : 0;
    };

    std::queue<std::array<int, 3>> skyQueue, blockQueue;
    int maxSky = std::clamp<int>(int(skyBrightness), 0, 15);
    for (int x = 0; x < 16; ++x) {
        for (int z = 0; z < 16; ++z) {
            bool topped = false;
            for (int y = out.minY + out.height - 1; y >= out.minY; --y) {
                int op = opacity(x, y, z);
                if (op >= 15) { topped = true; continue; }
                int level = maxSky - op;
                if (level > 0) {
                    out.setSky(x, y, z, uint8_t(level));
                    skyQueue.push({x, y, z});
                }
                uint8_t emit = registry.info(localRuntime(x, y, z)).lightEmission;
                if (emit > 0) {
                    out.setBlock(x, y, z, emit);
                    blockQueue.push({x, y, z});
                }
            }
            (void)topped;
        }
    }

    auto flood = [&](std::queue<std::array<int, 3>>& q, bool isSky) {
        while (!q.empty()) {
            auto [x, y, z] = q.front();
            q.pop();
            uint8_t cur = isSky ? out.getSky(x, y, z) : out.getBlock(x, y, z);
            if (cur <= 1) continue;
            uint8_t next = uint8_t(cur - (isSky ? 1 : 1));
            for (auto& d : kNeighbors) {
                int nx = x + d[0], ny = y + d[1], nz = z + d[2];
                if (!inside(nx, ny, nz)) continue;
                int op = isSky && d[1] == 1 ? std::max(1, opacity(nx, ny, nz)) : opacity(nx, ny, nz);
                int propagated = next - op;
                uint8_t old = isSky ? out.getSky(nx, ny, nz) : out.getBlock(nx, ny, nz);
                if (propagated > old) {
                    if (isSky) out.setSky(nx, ny, nz, uint8_t(propagated));
                    else out.setBlock(nx, ny, nz, uint8_t(propagated));
                    q.push({nx, ny, nz});
                }
            }
        }
    };
    flood(skyQueue, true);
    flood(blockQueue, false);
    (void)index;
    return out;
}

} // namespace obsidian::world
