#include "terrain.hpp"

#include <algorithm>
#include <cmath>

namespace obsidian {
namespace {

uint64_t splitmix64(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}
double smoothstep(double t) { return t * t * (3.0 - 2.0 * t); }

} // namespace

uint64_t TerrainGenerator::hash2(int64_t x, int64_t z, uint64_t salt) const {
    uint64_t h = seed_ ^ (salt * 0x2545F4914F6CDD1DULL);
    h ^= splitmix64(static_cast<uint64_t>(x) * 0x9E3779B97F4A7C15ULL);
    h ^= splitmix64(static_cast<uint64_t>(z) * 0xC2B2AE3D27D4EB4FULL + 0x165667919E3779F9ULL);
    return splitmix64(h);
}

double TerrainGenerator::value_noise(int32_t x, int32_t z, int32_t scale, uint64_t salt) const {
    int32_t gx = floor_div(x, scale);
    int32_t gz = floor_div(z, scale);
    double fx = static_cast<double>(x - gx * scale) / static_cast<double>(scale);
    double fz = static_cast<double>(z - gz * scale) / static_cast<double>(scale);
    auto corner = [&](int32_t cx, int32_t cz) {
        return static_cast<double>(hash2(cx, cz, salt) >> 11) /
               static_cast<double>(1ULL << 53);
    };
    double c00 = corner(gx, gz), c10 = corner(gx + 1, gz);
    double c01 = corner(gx, gz + 1), c11 = corner(gx + 1, gz + 1);
    double sx = smoothstep(std::min(1.0, std::max(0.0, fx)));
    double sz = smoothstep(std::min(1.0, std::max(0.0, fz)));
    double top = c00 + (c10 - c00) * sx;
    double bottom = c01 + (c11 - c01) * sx;
    return top + (bottom - top) * sz;
}

int32_t TerrainGenerator::surface_height(int32_t x, int32_t z) const {
    double hills = value_noise(x, z, 48, 1) * 14.0;
    double detail = value_noise(x, z, 13, 2) * 4.0;
    double mountains = value_noise(x, z, 90, 3);
    mountains = mountains * mountains * mountains * 26.0;
    double h = 58.0 + hills + detail + mountains;
    return static_cast<int32_t>(std::floor(h));
}

void TerrainGenerator::generate_column(ChunkStore& store, int32_t dimension, int32_t cx,
                                       int32_t cz) const {
    const BlockRegistry& reg = store.registry();
    DimensionRange range = store.dimension_range(dimension);
    int32_t min_y = range.min_block_y();
    uint32_t bedrock = reg.canonical_id("minecraft:bedrock");
    uint32_t stone = reg.canonical_id("minecraft:stone");
    uint32_t dirt = reg.canonical_id("minecraft:dirt");
    uint32_t grass = reg.canonical_id("minecraft:grass_block");
    uint32_t sand = reg.canonical_id("minecraft:sand");
    uint32_t gravel = reg.canonical_id("minecraft:gravel");
    uint32_t water = reg.canonical_id("minecraft:water");
    uint32_t snow_block = reg.canonical_id("minecraft:snow_block");
    uint32_t log = reg.canonical_id("minecraft:oak_log");
    uint32_t leaves = reg.canonical_id("minecraft:leaves");
    uint32_t tall_grass = reg.canonical_id("minecraft:tall_grass");
    uint32_t coal_ore = reg.canonical_id("minecraft:coal_ore");
    uint32_t iron_ore = reg.canonical_id("minecraft:iron_ore");
    uint32_t gold_ore = reg.canonical_id("minecraft:gold_ore");
    uint32_t diamond_ore = reg.canonical_id("minecraft:diamond_ore");

    for (int32_t lx = 0; lx < 16; ++lx) {
        for (int32_t lz = 0; lz < 16; ++lz) {
            int32_t wx = cx * 16 + lx;
            int32_t wz = cz * 16 + lz;
            int32_t surface = surface_height(wx, wz);
            surface = std::max(min_y + 1, std::min(range.max_block_y() - 8, surface));
            bool snowy = surface >= 82;
            bool beach = surface <= sea_level() + 2;
            for (int32_t y = min_y; y <= surface; ++y) {
                uint32_t block;
                if (y == min_y || (y == min_y + 1 && hash2(wx, wz, 77) % 4 == 0)) {
                    block = bedrock;
                } else if (y > surface - 4) {
                    if (y == surface) {
                        block = beach ? sand : (snowy ? snow_block : grass);
                    } else {
                        block = beach ? sand : dirt;
                    }
                } else {
                    block = stone;
                    uint64_t ore_hash = hash2(wx * 31 + y, wz * 17 - y, 99);
                    if (y < 16 && ore_hash % 900 == 0) block = diamond_ore;
                    else if (y < 40 && ore_hash % 500 == 0) block = gold_ore;
                    else if (y < 56 && ore_hash % 220 == 0) block = iron_ore;
                    else if (ore_hash % 160 == 0) block = coal_ore;
                }
                store.set_block(dimension, wx, y, wz, block);
            }
            // Water fill up to sea level over submerged ground.
            for (int32_t y = surface + 1; y <= sea_level(); ++y)
                store.set_block(dimension, wx, y, wz, water);
            // Gravel patches on the lake bed.
            if (surface < sea_level() && hash2(wx, wz, 55) % 7 == 0)
                store.set_block(dimension, wx, surface, wz, gravel);
            // Vegetation on dry grass.
            if (surface == std::max(min_y + 1, std::min(range.max_block_y() - 8, surface_height(wx, wz))) &&
                surface > sea_level() && surface < 80) {
                uint64_t veg = hash2(wx, wz, 1234);
                if (veg % 23 == 0) {
                    store.set_block(dimension, wx, surface + 1, wz, tall_grass);
                } else if (veg % 140 == 0 && surface + 7 <= range.max_block_y()) {
                    // A small oak: trunk plus a leaf canopy clipped by set_block bounds.
                    for (int32_t ty = 1; ty <= 4; ++ty)
                        store.set_block(dimension, wx, surface + ty, wz, log);
                    for (int32_t dx = -2; dx <= 2; ++dx)
                        for (int32_t dz = -2; dz <= 2; ++dz)
                            for (int32_t dy = 3; dy <= 5; ++dy) {
                                if (dx == 0 && dz == 0 && dy < 5) continue;
                                if (std::abs(dx) == 2 && std::abs(dz) == 2 && hash2(wx + dx, wz + dz, dy) % 2 == 0)
                                    continue;
                                IVec3 p{wx + dx, surface + dy, wz + dz};
                                if (store.block_at(dimension, p) == reg.air_id())
                                    store.set_block(dimension, p, leaves);
                            }
                }
            }
        }
    }
}

void TerrainGenerator::generate_area(ChunkStore& store, int32_t dimension, int32_t center_cx,
                                     int32_t center_cz, int32_t radius_chunks) const {
    for (int32_t cx = center_cx - radius_chunks; cx <= center_cx + radius_chunks; ++cx)
        for (int32_t cz = center_cz - radius_chunks; cz <= center_cz + radius_chunks; ++cz)
            generate_column(store, dimension, cx, cz);
}

} // namespace obsidian
