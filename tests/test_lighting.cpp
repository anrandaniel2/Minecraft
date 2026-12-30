#include "engine/core/test/test.h"
#include "world/lighting/light_propagator.h"
#include "world/streaming/chunk_manager.h"
#include "world/blocks/block_registry.h"

using namespace obsidian::world;

OBS_TEST(lighting_sky_and_block_propagation) {
    auto& reg = BlockRegistry::instance();
    reg.loadDefaults();
    uint32_t stone = reg.runtimeId("minecraft:stone");
    uint32_t glow = reg.runtimeId("minecraft:glowstone");

    ChunkManager mgr;
    ChunkColumn& c = mgr.get_or_create(0, 0);
    c.set_residency(ChunkResidency::Resident);

    // 3x3 stone roof at y=70; glowstone lamp below at (0, 66, 0).
    for (int x = 4; x <= 6; ++x)
        for (int z = 4; z <= 6; ++z)
            c.set_block_at(x, 70, z, stone);
    c.set_block_at(0, 66, 0, glow);

    LightPropagator light(mgr);
    light.propagate_column(0, 0);

    // Open sky has full skylight, stone roof blocks it.
    OBS_CHECK_EQ(mgr.sky_light(10, 80, 10), 15u);
    OBS_CHECK_EQ(mgr.sky_light(5, 70, 5), 0u);
    OBS_CHECK(mgr.sky_light(5, 69, 5) < 15); // shadow underneath

    // Emissive block and decay into adjacent air.
    OBS_CHECK_EQ(mgr.block_light(0, 66, 0), 15u);
    OBS_CHECK_EQ(mgr.block_light(1, 66, 0), 14u);
    OBS_CHECK_EQ(mgr.block_light(4, 66, 0), 11u);
    OBS_CHECK_EQ(mgr.block_light(0, 66, 0), 15u);
}

OBS_TEST(lighting_crosses_chunk_boundary) {
    auto& reg = BlockRegistry::instance();
    reg.loadDefaults();
    ChunkManager mgr;
    mgr.get_or_create(0, 0).set_residency(ChunkResidency::Resident);
    mgr.get_or_create(1, 0).set_residency(ChunkResidency::Resident);
    uint32_t glow = reg.runtimeId("minecraft:glowstone");
    mgr.column(0, 0)->set_block_at(15, 40, 8, glow);

    LightPropagator light(mgr);
    light.propagate_region(0, 0, 1, 0);

    // Glow at x=15 spills one block into chunk (1, 0) at x=16.
    OBS_CHECK_EQ(mgr.block_light(15, 40, 8), 15u);
    OBS_CHECK_EQ(mgr.block_light(16, 40, 8), 14u);
    OBS_CHECK_EQ(mgr.block_light(18, 40, 8), 12u);
}
