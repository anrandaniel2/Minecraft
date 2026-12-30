#include "engine/core/test/test.h"
#include "world/meshing/section_mesher.h"
#include "world/meshing/block_geometry.h"
#include "world/meshing/chunk_pipeline.h"
#include "world/streaming/chunk_manager.h"
#include "world/lighting/light_propagator.h"
#include "world/blocks/block_registry.h"
#include "engine/core/math/frustum.h"
#include <chrono>
#include <thread>
#include <cmath>

using namespace obsidian::world;
using namespace obsidian::math;

namespace {
ChunkManager& mesh_test_world() {
    static ChunkManager mgr;
    return mgr;
}
} // namespace

OBS_TEST(mesh_face_winding_tables_are_outward_ccw) {
    // For every face, cross(v1-v0, v2-v0) must equal the outward normal.
    for (int f = 0; f < FACE_COUNT; ++f) {
        const auto& c = kFaceCorners[f];
        float ax = c[1][0] - c[0][0], ay = c[1][1] - c[0][1], az = c[1][2] - c[0][2];
        float bx = c[2][0] - c[0][0], by = c[2][1] - c[0][1], bz = c[2][2] - c[0][2];
        float nx = ay * bz - az * by;
        float ny = az * bx - ax * bz;
        float nz = ax * by - ay * bx;
        OBS_CHECK_LT(std::abs(nx - kFaceNormals[f][0]), 1e-5f);
        OBS_CHECK_LT(std::abs(ny - kFaceNormals[f][1]), 1e-5f);
        OBS_CHECK_LT(std::abs(nz - kFaceNormals[f][2]), 1e-5f);
    }
}

OBS_TEST(mesh_single_block_six_faces) {
    auto& reg = BlockRegistry::instance();
    reg.loadDefaults();
    auto& mgr = mesh_test_world();
    uint32_t stone = reg.runtimeId("minecraft:stone");
    ChunkColumn& c = mgr.get_or_create(0, 0);
    c.set_residency(ChunkResidency::Resident);
    c.set_block_at(8, 80, 8, stone);

    SectionMesher mesher(mgr);
    SectionMesh mesh;
    auto stats = mesher.mesh_section(0, 0, world_y_to_section(80), mesh);

    // A lone cube emits 6 faces into the opaque layer.
    OBS_CHECK_EQ(stats.quads[(int)MeshLayer::Opaque], 6u);
    OBS_CHECK_EQ(stats.quads[(int)MeshLayer::Cutout], 0u);
    OBS_CHECK_EQ(stats.quads[(int)MeshLayer::Translucent], 0u);
    OBS_CHECK_EQ(mesh.vertices[(int)MeshLayer::Opaque].size(), 24u);
    OBS_CHECK_EQ(mesh.indices[(int)MeshLayer::Opaque].size(), 36u);

    // All vertices live inside the section bounds.
    for (const auto& v : mesh.vertices[(int)MeshLayer::Opaque]) {
        OBS_CHECK(v.x >= 0.0f && v.x <= 16.0f);
        OBS_CHECK(v.y >= 0.0f && v.y <= 16.0f);
        OBS_CHECK(v.z >= 0.0f && v.z <= 16.0f);
    }
}

OBS_TEST(mesh_adjacent_blocks_cull_shared_faces) {
    auto& reg = BlockRegistry::instance();
    reg.loadDefaults();
    auto& mgr = mesh_test_world();
    uint32_t stone = reg.runtimeId("minecraft:stone");
    ChunkColumn& c = mgr.get_or_create(1, 1);
    c.set_residency(ChunkResidency::Resident);
    // Two stone blocks side by side along X.
    c.set_block_at(20, 40, 20, stone);
    c.set_block_at(21, 40, 20, stone);

    SectionMesher mesher(mgr);
    SectionMesh mesh;
    auto stats = mesher.mesh_section(1, 1, world_y_to_section(40), mesh);
    OBS_CHECK_EQ(stats.quads[(int)MeshLayer::Opaque], 10u); // 12 - 2 shared

    // Bury a block completely: the enclosed middle block emits no faces.
    c.set_block_at(22, 40, 20, stone); // the enclosed block itself
    c.set_block_at(22, 39, 20, stone);
    c.set_block_at(22, 41, 20, stone);
    c.set_block_at(22, 40, 19, stone);
    c.set_block_at(22, 40, 21, stone);
    c.set_block_at(23, 40, 20, stone); // +X neighbor
    auto stats2 = mesher.mesh_section(1, 1, world_y_to_section(40), mesh);
    // Faces now: A=5, B=4, enclosed=0, five shell blocks=5 each => 34.
    OBS_CHECK_EQ(stats2.quads[(int)MeshLayer::Opaque], 34u);
}

OBS_TEST(mesh_cross_boundary_culling) {
    auto& reg = BlockRegistry::instance();
    reg.loadDefaults();
    auto& mgr = mesh_test_world();
    uint32_t stone = reg.runtimeId("minecraft:stone");
    // Block at the west edge of chunk (2,0) and one just across the border in
    // chunk (1,0): the shared boundary faces must both be culled.
    mgr.get_or_create(2, 0).set_residency(ChunkResidency::Resident);
    mgr.get_or_create(1, 0).set_residency(ChunkResidency::Resident);
    mgr.column(2, 0)->set_block_at(32, 10, 5, stone);  // x=32 is chunk 2, local 0
    mgr.column(1, 0)->set_block_at(31, 10, 5, stone);  // x=31 is chunk 1, local 15

    SectionMesher mesher(mgr);
    SectionMesh mesh;
    auto stats = mesher.mesh_section(2, 0, world_y_to_section(10), mesh);
    // Without the neighbor, 6 faces; with it, 5 (west face culled).
    OBS_CHECK_EQ(stats.quads[(int)MeshLayer::Opaque], 5u);
}

OBS_TEST(mesh_water_surface_and_layers) {
    auto& reg = BlockRegistry::instance();
    reg.loadDefaults();
    auto& mgr = mesh_test_world();
    uint32_t water = reg.runtimeId("minecraft:water");
    uint32_t stone = reg.runtimeId("minecraft:stone");
    ChunkColumn& c = mgr.get_or_create(3, 0);
    c.set_residency(ChunkResidency::Resident);
    // Stone floor, one water block above it (exposed surface).
    c.set_block_at(50, 20, 2, stone);
    c.set_block_at(50, 21, 2, water);

    SectionMesher mesher(mgr);
    SectionMesh mesh;
    auto stats = mesher.mesh_section(3, 0, world_y_to_section(21), mesh);

    // Water emits: top surface + 4 sides (bottom rests on stone, culled).
    OBS_CHECK_EQ(stats.quads[(int)MeshLayer::Translucent], 5u);
    // Surface vertices sit at 14/16 of the block height.
    float expectedY = (21 - section_to_world_y(world_y_to_section(21))) + 0.875f;
    bool foundSurface = false;
    for (const auto& v : mesh.vertices[(int)MeshLayer::Translucent]) {
        if (std::abs(v.y - expectedY) < 1e-4f && v.face == FACE_UP) foundSurface = true;
        OBS_CHECK(v.y <= expectedY + 1e-4f); // nothing above the surface
    }
    OBS_CHECK(foundSurface);

    // Stacked water column: internal faces merged, surface at top cell only.
    c.set_block_at(51, 21, 2, water);
    c.set_block_at(51, 22, 2, water);
    auto stats2 = mesher.mesh_section(3, 0, world_y_to_section(21), mesh);
    // A: top+3 sides (its +X side merges into B) = 4.
    // B bottom: 3 sides + bottom face = 4; B top: 4 sides + surface = 5. Total 13.
    OBS_CHECK_EQ(stats2.quads[(int)MeshLayer::Translucent], 13u);
}

OBS_TEST(mesh_cross_plant_and_glass) {
    auto& reg = BlockRegistry::instance();
    reg.loadDefaults();
    auto& mgr = mesh_test_world();
    uint32_t grass = reg.runtimeId("minecraft:grass");
    uint32_t glass = reg.runtimeId("minecraft:glass");
    ChunkColumn& c = mgr.get_or_create(4, 0);
    c.set_residency(ChunkResidency::Resident);
    c.set_block_at(64, 30, 0, grass);
    c.set_block_at(65, 30, 0, glass);
    c.set_block_at(66, 30, 0, glass);

    SectionMesher mesher(mgr);
    SectionMesh mesh;
    auto stats = mesher.mesh_section(4, 0, world_y_to_section(30), mesh);

    // Cross plant: 2 quads x 2 sides = 4 cutout quads.
    OBS_CHECK_EQ(stats.quads[(int)MeshLayer::Cutout], 4u);
    // Glass pair merges: 2 adjacent glass blocks share no internal faces.
    OBS_CHECK_EQ(stats.quads[(int)MeshLayer::Translucent], 10u); // 2 * (6-1)
}

OBS_TEST(mesh_light_and_biome_tint) {
    auto& reg = BlockRegistry::instance();
    reg.loadDefaults();
    BiomeRegistry::instance().loadDefaults();
    auto& mgr = mesh_test_world();
    uint32_t stone = reg.runtimeId("minecraft:stone");
    uint32_t glow = reg.runtimeId("minecraft:glowstone");
    uint32_t leaves = reg.runtimeId("minecraft:oak_leaves");
    ChunkColumn& c = mgr.get_or_create(5, 0);
    c.set_residency(ChunkResidency::Resident);
    c.set_block_at(80, 40, 0, glow);
    c.set_block_at(81, 40, 0, stone);
    c.set_block_at(82, 40, 0, leaves);
    c.set_biome_at(80, 40, 0, (uint32_t)BiomeId::Forest);

    LightPropagator light(mgr);
    light.propagate_column(5, 0);

    SectionMesher mesher(mgr);
    SectionMesh mesh;
    mesher.mesh_section(5, 0, world_y_to_section(40), mesh);

    // Light is packed (sky<<4)|block, sampled from the cell each face looks
    // into. Stone/glowstone are opaque cubes, so their shared face is culled;
    // verify the UP faces instead (sampled from the air above, y=41):
    //   above glowstone (80,41,0): block 14 (spill); above stone (81,41,0): 13.
    const auto& opaque = mesh.vertices[(int)MeshLayer::Opaque];
    bool foundStoneTop = false, foundGlowTop = false, foundSpillFace = false;
    for (const auto& v : opaque) {
        if (v.face == FACE_UP && std::abs(v.x - 2.0f) < 1e-4f) {
            OBS_CHECK_EQ((uint32_t)((v.light >> 4) & 0xF), 15u); // open sky
            OBS_CHECK_EQ((uint32_t)(v.light & 0xF), 13u);        // lamp spill
            foundStoneTop = true;
        }
        if (v.face == FACE_UP && std::abs(v.x - 0.0f) < 1e-4f) {
            OBS_CHECK_EQ((uint32_t)(v.light & 0xF), 14u);
            foundGlowTop = true;
        }
        if (v.face == FACE_EAST && std::abs(v.x - 2.0f) < 1e-4f) {
            // Neighbor cell (82,40,0) holds leaves; light must detour around
            // the opaque stone: 15 -> 14 -> 13 -> 12 -> 11 (down into leaves).
            OBS_CHECK_EQ((uint32_t)(v.light & 0xF), 11u);
            foundSpillFace = true;
        }
    }
    OBS_CHECK(foundStoneTop);
    OBS_CHECK(foundGlowTop);
    OBS_CHECK(foundSpillFace);

    // Leaves are foliage-tinted with the Forest biome color.
    const auto& cutout = mesh.vertices[(int)MeshLayer::Cutout];
    OBS_CHECK(!cutout.empty());
    uint32_t forestFoliage = BiomeRegistry::instance()
                                 .byIdOrPlains((uint32_t)BiomeId::Forest).foliageColor;
    OBS_CHECK_EQ(cutout[0].r, (uint8_t)((forestFoliage >> 16) & 0xFF));
    OBS_CHECK_EQ(cutout[0].g, (uint8_t)((forestFoliage >> 8) & 0xFF));
    OBS_CHECK_EQ(cutout[0].b, (uint8_t)(forestFoliage & 0xFF));
}

OBS_TEST(mesh_pipeline_async_publish_and_evict) {
    auto& reg = BlockRegistry::instance();
    reg.loadDefaults();
    auto& mgr = mesh_test_world();
    uint32_t stone = reg.runtimeId("minecraft:stone");
    // Three resident columns; middle one has terrain.
    for (int cx = 90; cx <= 92; ++cx) {
        ChunkColumn& c = mgr.get_or_create(cx, 90);
        c.set_residency(ChunkResidency::Resident);
        for (int lx = 0; lx < 16; ++lx)
            for (int lz = 0; lz < 16; ++lz)
                c.set_block_at(cx * 16 + lx, 45, 90 * 16 + lz, stone);
    }

    obsidian::threading::ThreadPool pool(2);
    ChunkMeshPipeline pipeline(mgr, pool, 1);
    pipeline.set_max_in_flight(2);

    int submitted = pipeline.update(91, 90);
    // Bounded budget: never more than maxInFlight submitted per pass.
    OBS_CHECK_LE(submitted, 2);

    // Pump update() until the pool publishes all three columns (bounded wait).
    for (int i = 0; i < 200 && pipeline.published_count() < 3; ++i) {
        pipeline.update(91, 90);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    OBS_CHECK_EQ(pipeline.published_count(), 3u);
    OBS_CHECK_EQ(pipeline.in_flight(), 0u);

    const ColumnMesh* mid = pipeline.published(91, 90);
    OBS_REQUIRE(mid != nullptr);
    OBS_CHECK_EQ(mid->cx, 91);
    OBS_CHECK(mid->sections[world_y_to_section(45)].triangle_count() > 0);
    OBS_CHECK(mgr.column(91, 90)->residency() == ChunkResidency::Meshed);
    OBS_CHECK(pipeline.revision() >= 3);

    // Moving far away evicts all published meshes.
    pipeline.update(200, 200);
    OBS_CHECK_EQ(pipeline.published_count(), 0u);
}

OBS_TEST(frustum_culling_planes) {
    Mat4 vp = Mat4::perspective(90.0f * 3.14159265f / 180.0f, 16.0f / 9.0f, 0.1f, 100.0f) *
              Mat4::look_at({0, 70, 0}, {0, 70, -10}, {0, 1, 0});
    Frustum fr = Frustum::from_view_proj(vp);

    // Directly ahead: visible. Behind the camera: culled.
    AABB ahead{{-8, 60, -40}, {8, 80, -20}};
    AABB behind{{-8, 60, 20}, {8, 80, 40}};
    OBS_CHECK(fr.intersects_aabb(ahead));
    OBS_CHECK(!fr.intersects_aabb(behind));

    // Sphere tests around the view axis.
    OBS_CHECK(fr.contains_sphere(0, 70, -30, 2.0f));
    OBS_CHECK(!fr.contains_sphere(0, 70, 30, 2.0f));
}
