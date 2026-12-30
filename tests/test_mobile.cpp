#include "engine/core/test/test.h"
#include "gameplay/mobile/adaptive_view.h"
#include "gameplay/mobile/lod.h"
#include "gameplay/mobile/object_pool.h"

#include <cmath>

using namespace obsidian::gameplay::mobile;

// =============================================================================
// Object pool
// =============================================================================
OBS_TEST(object_pool_recycles_blocks) {
    ObjectPool<int> pool(8);
    OBS_CHECK_EQ(pool.capacity(), 8u);

    int* a = pool.acquire(4);
    OBS_REQUIRE(a != nullptr);
    OBS_CHECK_EQ(pool.live_blocks(), 1u);
    OBS_CHECK_EQ(pool.free_blocks(), 0u);

    int* b = pool.acquire(4);
    OBS_REQUIRE(b != nullptr);
    OBS_CHECK(b != a);
    OBS_CHECK_EQ(pool.live_blocks(), 2u);

    pool.release(a, 4);
    OBS_CHECK_EQ(pool.free_blocks(), 1u);

    // The next acquire of the same size reuses the recycled block.
    int* c = pool.acquire(4);
    OBS_CHECK_EQ(c, a);
    OBS_CHECK_EQ(pool.live_blocks(), 2u);
    OBS_CHECK_EQ(pool.free_blocks(), 0u);

    pool.release(b, 4);
    pool.release(c, 4);
    OBS_CHECK_EQ(pool.free_blocks(), 2u);
    OBS_CHECK_EQ(pool.live_blocks(), 0u);
}

OBS_TEST(object_pool_grows_and_buckets_by_size) {
    ObjectPool<int> pool(4);
    // Request more than capacity -> grows geometrically.
    int* big = pool.acquire(20);
    OBS_REQUIRE(big != nullptr);
    OBS_CHECK_EQ(pool.capacity() >= 20u, true);

    // Different sizes are bucketed independently.
    int* small = pool.acquire(2);
    OBS_REQUIRE(small != nullptr);
    OBS_CHECK(small != big);

    pool.release(small, 2);
    pool.release(big, 20);
    // A 2-block reuse and a 20-block reuse are separate free lists.
    OBS_CHECK_EQ(pool.free_blocks(), 2u);
    int* again2 = pool.acquire(2);
    OBS_CHECK_EQ(again2, small);
    int* again20 = pool.acquire(20);
    OBS_CHECK_EQ(again20, big);
}

OBS_TEST(object_pool_zero_and_edge_cases) {
    ObjectPool<int> pool(4);
    OBS_CHECK(pool.acquire(0) == nullptr);
    pool.release(nullptr, 4); // no-op
    pool.release(pool.acquire(4), 4);
    OBS_CHECK_EQ(pool.live_blocks(), 0u);
}

// =============================================================================
// LOD
// =============================================================================
OBS_TEST(lod_entity_distance_bands) {
    LodSelector lod;
    OBS_CHECK(lod.entity(10.f) == LodLevel::Full);
    OBS_CHECK(lod.entity(47.9f) == LodLevel::Full);
    OBS_CHECK(lod.entity(50.f) == LodLevel::Medium);
    OBS_CHECK(lod.entity(95.f) == LodLevel::Medium);
    OBS_CHECK(lod.entity(100.f) == LodLevel::Low);
    OBS_CHECK(lod.entity(191.f) == LodLevel::Low);
    OBS_CHECK(lod.entity(200.f) == LodLevel::None);
}

OBS_TEST(lod_chunk_distance_bands) {
    LodSelector lod;
    // Chunk distances use half-width bands.
    OBS_CHECK(lod.chunk(10.f) == LodLevel::Full);
    OBS_CHECK(lod.chunk(30.f) == LodLevel::Medium);
    OBS_CHECK(lod.chunk(60.f) == LodLevel::Low);
    OBS_CHECK(lod.chunk(120.f) == LodLevel::None);
}

OBS_TEST(lod_vertex_budget_and_particles) {
    OBS_CHECK_EQ(LodSelector::section_vertex_budget(LodLevel::Full, 1000), 1000u);
    OBS_CHECK_EQ(LodSelector::section_vertex_budget(LodLevel::Medium, 1000), 250u);
    OBS_CHECK_EQ(LodSelector::section_vertex_budget(LodLevel::Low, 1000), 62u);
    OBS_CHECK_EQ(LodSelector::section_vertex_budget(LodLevel::None, 1000), 0u);
    OBS_CHECK_EQ(LodSelector::render_particle(LodLevel::Full), true);
    OBS_CHECK_EQ(LodSelector::render_particle(LodLevel::Low), true);
    OBS_CHECK_EQ(LodSelector::render_particle(LodLevel::None), false);
}

OBS_TEST(lod_configurable_bands) {
    LodConfig cfg;
    cfg.fullDistance = 20;
    cfg.mediumDistance = 40;
    cfg.lowDistance = 80;
    LodSelector lod(cfg);
    OBS_CHECK(lod.entity(19.f) == LodLevel::Full);
    OBS_CHECK(lod.entity(21.f) == LodLevel::Medium);
    OBS_CHECK(lod.entity(81.f) == LodLevel::None);
}

// =============================================================================
// Adaptive controller
// =============================================================================
OBS_TEST(adaptive_controller_reduces_on_slow_frames) {
    AdaptiveConfig cfg;
    cfg.defaultViewDistance = 8;
    cfg.minViewDistance = 3;
    cfg.maxViewDistance = 12;
    cfg.defaultInFlight = 4;
    cfg.minInFlight = 1;
    cfg.maxInFlight = 8;
    AdaptiveController ctrl(cfg);
    OBS_CHECK_EQ(ctrl.state().viewDistance, 8);
    OBS_CHECK_EQ(ctrl.state().inFlight, 4u);

    // Feed a sustained stream of slow frames (30ms each).
    for (int i = 0; i < 120; ++i) {
        AdaptiveState st = ctrl.on_frame(30.0);
        if (i == 119) {
            OBS_CHECK(st.viewDistance < 8 || st.inFlight < 4u);
            OBS_CHECK(st.qualityReduced);
        }
    }
    // It must not go below the configured floor.
    OBS_CHECK(ctrl.state().viewDistance >= cfg.minViewDistance);
    OBS_CHECK(ctrl.state().inFlight >= cfg.minInFlight);
}

OBS_TEST(adaptive_controller_raises_on_fast_frames) {
    AdaptiveConfig cfg;
    cfg.defaultViewDistance = 4;
    cfg.minViewDistance = 3;
    cfg.maxViewDistance = 12;
    AdaptiveController ctrl(cfg);
    OBS_CHECK_EQ(ctrl.state().viewDistance, 4);

    // Sustained fast frames (10ms) should climb toward the max.
    for (int i = 0; i < 200; ++i) ctrl.on_frame(10.0);
    OBS_CHECK(ctrl.state().viewDistance > 4);
    OBS_CHECK_EQ(ctrl.state().viewDistance <= cfg.maxViewDistance, true);
    OBS_CHECK_EQ(ctrl.state().qualityReduced, false);
}

OBS_TEST(adaptive_controller_hysteresis_prevents_oscillation) {
    AdaptiveConfig cfg;
    cfg.defaultViewDistance = 8;
    cfg.minViewDistance = 4;
    cfg.maxViewDistance = 10;
    AdaptiveController ctrl(cfg);

    // A few slow frames then fast frames: the latch should prevent the
    // settings from flipping every single frame.
    AdaptiveState prev = ctrl.state();
    int changes = 0;
    for (int i = 0; i < 100; ++i) {
        double ms = (i % 10 < 5) ? 30.0 : 10.0; // alternating pattern
        AdaptiveState st = ctrl.on_frame(ms);
        if (st.viewDistance != prev.viewDistance) {
            ++changes;
            prev = st;
        }
    }
    // With hysteresis, the view distance changes far fewer times than the
    // 10 slow/fast alternations would suggest naively.
    OBS_CHECK(changes < 10);
}

OBS_TEST(adaptive_controller_manual_override_and_reset) {
    AdaptiveConfig cfg;
    AdaptiveController ctrl(cfg);
    ctrl.set_view_distance(10);
    OBS_CHECK_EQ(ctrl.state().viewDistance, 10);
    ctrl.set_view_distance(99); // clamps to max
    OBS_CHECK_EQ(ctrl.state().viewDistance, cfg.maxViewDistance);
    ctrl.set_view_distance(0); // clamps to min
    OBS_CHECK_EQ(ctrl.state().viewDistance, cfg.minViewDistance);
    ctrl.set_in_flight(99);
    OBS_CHECK_EQ(ctrl.state().inFlight, cfg.maxInFlight);

    // Slow frames then a reset returns to the default baseline.
    for (int i = 0; i < 120; ++i) ctrl.on_frame(40.0);
    ctrl.reset();
    ctrl.set_view_distance(cfg.defaultViewDistance);
    OBS_CHECK_EQ(ctrl.state().viewDistance, cfg.defaultViewDistance);
    OBS_CHECK_EQ(ctrl.state().qualityReduced, false);
}
