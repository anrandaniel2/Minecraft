#include "test_framework.hpp"

#include "../src/meshing/mesher.hpp"
#include "../src/world/chunk_store.hpp"

using namespace obsidian;

namespace {

class MapSampler final : public WorldSampler {
public:
    explicit MapSampler(const BlockRegistry& registry) : registry_(registry) {}
    std::unordered_map<IVec3, uint32_t> blocks;
    uint8_t light = 15;
    uint32_t block_at(int32_t x, int32_t y, int32_t z) const override {
        auto it = blocks.find({x, y, z});
        return it == blocks.end() ? registry_.air_id() : it->second;
    }
    uint8_t sky_light_at(int32_t, int32_t, int32_t) const override { return light; }
    const BlockRegistry& registry_;
};

} // namespace

void run_meshing_tests() {
    BlockRegistry registry = make_builtin_registry();
    BiomeTintTable tints;
    Mesher mesher(registry, &tints);
    uint32_t stone = registry.canonical_id("minecraft:stone");
    uint32_t glass = registry.canonical_id("minecraft:glass");
    uint32_t water = registry.canonical_id("minecraft:water");
    uint32_t slab = registry.canonical_id("minecraft:stone_slab");
    uint32_t tall_grass = registry.canonical_id("minecraft:tall_grass");

    { // single cube -> 6 quads
        MapSampler world(registry);
        world.blocks[{0, 0, 0}] = stone;
        MeshOutput out = mesher.mesh_section(world, {0, 0, 0});
        CHECK(out.total_quads() == 6);
        CHECK(out.opaque.quad_count() == 6);
        CHECK(out.solid_blocks == 1);
        CHECK(out.has_bounds);
    }
    { // two adjacent cubes -> 10 quads
        MapSampler world(registry);
        world.blocks[{0, 0, 0}] = stone;
        world.blocks[{1, 0, 0}] = stone;
        MeshOutput out = mesher.mesh_section(world, {0, 0, 0});
        CHECK(out.total_quads() == 10);
    }
    { // glass pair -> internal faces culled -> 10 quads, translucent stream
        MapSampler world(registry);
        world.blocks[{0, 0, 0}] = glass;
        world.blocks[{1, 0, 0}] = glass;
        MeshOutput out = mesher.mesh_section(world, {0, 0, 0});
        CHECK(out.total_quads() == 10);
        CHECK(out.translucent.quad_count() == 10);
    }
    { // solid 3x3x3 -> 54 quads (surface only)
        MapSampler world(registry);
        for (int x = 0; x < 3; ++x)
            for (int y = 0; y < 3; ++y)
                for (int z = 0; z < 3; ++z) world.blocks[{x, y, z}] = stone;
        MeshOutput out = mesher.mesh_section(world, {0, 0, 0});
        CHECK(out.total_quads() == 54);
    }
    { // water pair: shared side culled, liquid stream
        MapSampler world(registry);
        world.blocks[{0, 0, 0}] = water;
        world.blocks[{1, 0, 0}] = water;
        MeshOutput out = mesher.mesh_section(world, {0, 0, 0});
        CHECK(out.liquid.quad_count() == 10);
        // Top face lowered (0.875) when above is not water.
        bool saw_lowered_top = false;
        for (const auto& v : out.liquid.vertices)
            if (v.y > 0.86f && v.y < 0.88f) saw_lowered_top = true;
        CHECK(saw_lowered_top);
    }
    { // slab: 6 faces of its box
        MapSampler world(registry);
        world.blocks[{0, 0, 0}] = slab;
        MeshOutput out = mesher.mesh_section(world, {0, 0, 0});
        CHECK(out.total_quads() == 6);
        bool saw_half_top = false;
        for (const auto& v : out.opaque.vertices)
            if (v.y == 0.5f) saw_half_top = true;
        CHECK(saw_half_top);
    }
    { // cross plant: 2 diagonal quads, double-sided -> 4 quads
        MapSampler world(registry);
        world.blocks[{0, 0, 0}] = tall_grass;
        MeshOutput out = mesher.mesh_section(world, {0, 0, 0});
        CHECK(out.total_quads() == 4);
    }
    { // light nibbles propagate to vertices
        MapSampler world(registry);
        world.light = 7;
        world.blocks[{0, 0, 0}] = stone;
        MeshOutput out = mesher.mesh_section(world, {0, 0, 0});
        CHECK(!out.opaque.vertices.empty());
        CHECK(out.opaque.vertices[0].sky_light == 7);
    }
    { // empty section -> no geometry
        MapSampler world(registry);
        MeshOutput out = mesher.mesh_section(world, {0, 0, 0});
        CHECK(out.empty());
        CHECK(out.sampled_blocks == 4096);
    }
    { // chunk-boundary culling through ChunkStoreSampler
        ChunkStore store(registry);
        store.set_block(0, 15, 64, 0, stone);
        store.set_block(0, 16, 64, 0, stone); // neighbour in next chunk column
        ChunkStoreSampler sampler(store, 0, 1);
        MeshOutput out = mesher.mesh_section(sampler, {0, 64, 0});
        // The block at x=15 loses its +X face to the x=16 neighbour.
        CHECK(out.total_quads() == 5);
    }
    { // tint: grass block top face uses grass tint (greenish, not grey)
        MapSampler world(registry);
        uint32_t grass_block = registry.canonical_id("minecraft:grass_block");
        world.blocks[{0, 0, 0}] = grass_block;
        MeshOutput out = mesher.mesh_section(world, {0, 0, 0});
        CHECK(out.total_quads() == 6);
        // Find a top-face vertex (y==1) and verify green channel dominates.
        bool found = false;
        for (const auto& v : out.opaque.vertices) {
            if (v.y == 1.0f) {
                uint8_t r, g, b, a;
                unpack_abgr(v.colour, r, g, b, a);
                (void)a;
                CHECK(g >= r);
                found = true;
                break;
            }
        }
        CHECK(found);
    }
}
