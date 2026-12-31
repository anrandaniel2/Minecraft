#include "generation/generator.h"

#include <algorithm>
#include <cmath>

namespace obsidian {
namespace {

std::uint32_t hash(std::uint64_t x, std::uint64_t z, std::uint64_t seed) {
    auto value = x * 0x9e3779b97f4a7c15ULL ^ z * 0xbf58476d1ce4e5b9ULL ^ seed;
    value ^= value >> 30;
    value *= 0xbf58476d1ce4e5b9ULL;
    value ^= value >> 27;
    value *= 0x94d049bb133111ebULL;
    value ^= value >> 31;
    return static_cast<std::uint32_t>(value);
}

float fade(float value) { return value * value * value * (value * (value * 6.0f - 15.0f) + 10.0f); }
float mix(float a, float b, float amount) { return a + (b - a) * amount; }

} // namespace

float TerrainGenerator::noise(int x, int z, int octave) const {
    const auto scale = 1 << std::min(octave, 6);
    const auto cell_x = floor_div(x, scale);
    const auto cell_z = floor_div(z, scale);
    const auto local_x = static_cast<float>(x - cell_x * scale) / scale;
    const auto local_z = static_cast<float>(z - cell_z * scale) / scale;
    const auto sample = [&](int dx, int dz) {
        return static_cast<float>(hash(static_cast<std::uint32_t>(cell_x + dx),
                                      static_cast<std::uint32_t>(cell_z + dz),
                                      options_.seed + static_cast<std::uint64_t>(octave)) & 0xffff) / 65535.0f;
    };
    const auto a = mix(sample(0, 0), sample(1, 0), fade(local_x));
    const auto b = mix(sample(0, 1), sample(1, 1), fade(local_x));
    return mix(a, b, fade(local_z)) * 2.0f - 1.0f;
}

int TerrainGenerator::height(int x, int z) const {
    if (options_.dimension == -1) return 42 + static_cast<int>(noise(x, z, 2) * 15.0f);
    if (options_.dimension == 1) return 55 + static_cast<int>(noise(x, z, 3) * 8.0f);
    float continental = noise(x, z, 1) * 13.0f;
    float detail = noise(x, z, 3) * 5.0f + noise(x, z, 5) * 2.0f;
    return 48 + static_cast<int>(continental + detail);
}

std::uint8_t TerrainGenerator::biome_at(int x, int z) const {
    if (options_.dimension == -1) return 8; // nether wastes
    if (options_.dimension == 1) return 9;  // the end
    const auto temperature = noise(x + 1000, z - 1000, 2);
    if (temperature > 0.45f) return 1; // desert
    if (temperature < -0.5f) return 4; // snowy
    if (height(x, z) <= 45) return 0;  // ocean
    return 2;                          // plains/forest
}

std::uint32_t TerrainGenerator::block_at(int x, int y, int z) const {
    const auto surface = height(x, z);
    if (y <= 0) return 11; // bedrock
    if (options_.dimension == -1) {
        if (y > surface + 2) return 0;
        if (y == surface) return 14; // lava lakes
        return y > surface - 5 ? 26 : 1;
    }
    if (options_.dimension == 1) {
        if (y > surface) return 0;
        if (y == surface) return 27;
        return y > surface - 4 ? 27 : 25;
    }
    if (y > surface) {
        if (y <= 45 && surface < 45) return 6;
        return 0;
    }
    const auto biome = biome_at(x, z);
    if (y == surface) {
        if (surface <= 45) return 5;
        if (biome == 1) return 5;
        if (biome == 4) return 12;
        return 2;
    }
    if (y >= surface - 3) return biome == 1 || surface <= 45 ? 5 : 3;
    if (y >= surface - 8 && hash(x, y, z) % 37 == 0) return 20;
    if (y >= surface - 14 && hash(x + 17, y, z - 9) % 53 == 0) return 19;
    if (y >= surface - 20 && hash(x - 11, y, z + 7) % 71 == 0) return 18;
    if (y < 12 && hash(x + 31, y, z - 17) % 43 == 0) return 6;
    return 1;
}

Chunk TerrainGenerator::generate_chunk(const ChunkKey& key) const {
    Chunk chunk(key);
    for (int section_y = -4; section_y < 5; ++section_y) {
        std::array<std::uint32_t, kBlocksPerSubChunk> values{};
        for (int x = 0; x < 16; ++x) {
            for (int z = 0; z < 16; ++z) {
                for (int y = 0; y < 16; ++y) {
                    const auto world_x = key.x * 16 + x;
                    const auto world_z = key.z * 16 + z;
                    const auto world_y = section_y * 16 + y;
                    values[(static_cast<std::size_t>(x) << 8) |
                           (static_cast<std::size_t>(z) << 4) | y] = block_at(world_x, world_y, world_z);
                }
            }
        }
        auto section = SubChunk(section_y);
        section.layers() = {PalettedStorage::from_runtime_ids(values)};
        chunk.put_section(section);
    }
    for (int x = 0; x < 16; ++x) {
        for (int z = 0; z < 16; ++z) {
            chunk.biomes()[(x << 4) | z] = biome_at(key.x * 16 + x, key.z * 16 + z);
        }
    }
    // A small, deterministic tree pass keeps generation useful without requiring external data.
    if (options_.generate_structures && options_.dimension == 0) {
        for (int x = 2; x < 14; x += 5) {
            for (int z = 2; z < 14; z += 5) {
                const auto world_x = key.x * 16 + x;
                const auto world_z = key.z * 16 + z;
                if (hash(world_x, world_z, options_.seed) % 11 != 0) continue;
                const auto ground = height(world_x, world_z);
                if (ground <= 46 || biome_at(world_x, world_z) != 2) continue;
                for (int trunk = 1; trunk <= 4; ++trunk) chunk.set_block(world_x, ground + trunk, world_z, 7);
                for (int dx = -2; dx <= 2; ++dx) {
                    for (int dz = -2; dz <= 2; ++dz) {
                        for (int dy = 3; dy <= 5; ++dy) {
                            if (std::abs(dx) == 2 && std::abs(dz) == 2 && dy == 5) continue;
                            const auto px = world_x + dx;
                            const auto py = ground + dy;
                            const auto pz = world_z + dz;
                            if (px >= key.x * 16 && px < key.x * 16 + 16 &&
                                pz >= key.z * 16 && pz < key.z * 16 + 16 &&
                                chunk.get_block(px, py, pz) == 0) chunk.set_block(px, py, pz, 8);
                        }
                    }
                }
            }
        }
    }
    return chunk;
}

} // namespace obsidian
