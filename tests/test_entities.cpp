#include "engine/core/test/test.h"
#include "gameplay/entities/entity.h"

#include <cmath>

using namespace obsidian::gameplay;
using obsidian::math::vec3;

OBS_TEST(entity_store_upsert_and_lookup) {
    EntityStore store;
    OBS_CHECK_EQ(store.count(), 0u);

    Entity& e = store.upsert(7);
    OBS_CHECK_EQ(e.runtimeId, 7u);
    OBS_CHECK_EQ(store.count(), 1u);

    Entity* fetched = store.get(7);
    OBS_REQUIRE(fetched != nullptr);
    OBS_CHECK_EQ(fetched->runtimeId, 7u);

    store.upsert(7); // upsert is stable
    OBS_CHECK_EQ(store.count(), 1u);

    store.remove(7);
    OBS_CHECK_EQ(store.count(), 0u);
    OBS_CHECK(store.get(7) == nullptr);
}

OBS_TEST(entity_store_position_tracking) {
    EntityStore store;
    store.upsert(1);
    store.set_position(1, {10, 20, 30}, 1000);
    const Entity* e = store.get(1);
    OBS_REQUIRE(e != nullptr);
    OBS_CHECK_LT(std::abs(e->position.x - 10.f), 0.001f);
    OBS_CHECK_LT(std::abs(e->position.y - 20.f), 0.001f);
    OBS_CHECK_LT(std::abs(e->position.z - 30.f), 0.001f);
    // First snapshot: prev == curr (no motion).
    OBS_CHECK_LT(std::abs(e->prevPosition.x - 10.f), 0.001f);
    OBS_CHECK_EQ(e->updatedMs, 1000u);
    OBS_CHECK_EQ(e->prevUpdatedMs, 1000u);

    store.set_position(1, {20, 20, 30}, 1100); // moved +10 x after 100ms
    const Entity* e2 = store.get(1);
    OBS_REQUIRE(e2 != nullptr);
    OBS_CHECK_LT(std::abs(e2->position.x - 20.f), 0.001f);
    OBS_CHECK_LT(std::abs(e2->prevPosition.x - 10.f), 0.001f);
    OBS_CHECK_EQ(e2->updatedMs, 1100u);
    OBS_CHECK_EQ(e2->prevUpdatedMs, 1000u);
}

OBS_TEST(entity_store_velocity_and_rotation) {
    EntityStore store;
    store.upsert(2);
    store.set_velocity(2, {1.5f, -2.5f, 3.5f}, 500);
    store.set_rotation(2, 10.f, 20.f, 15.f, 25.f);
    const Entity* e = store.get(2);
    OBS_REQUIRE(e != nullptr);
    OBS_CHECK_EQ(e->hasVelocity, true);
    OBS_CHECK_LT(std::abs(e->velocity.x - 1.5f), 0.001f);
    OBS_CHECK_LT(std::abs(e->velocity.y + 2.5f), 0.001f);
    OBS_CHECK_LT(std::abs(e->velocity.z - 3.5f), 0.001f);
    OBS_CHECK_LT(std::abs(e->pitch - 10.f), 0.001f);
    OBS_CHECK_LT(std::abs(e->yaw - 20.f), 0.001f);
    OBS_CHECK_LT(std::abs(e->headYaw - 15.f), 0.001f);
    OBS_CHECK_LT(std::abs(e->bodyYaw - 25.f), 0.001f);
}

OBS_TEST(entity_store_interpolation) {
    EntityStore store;
    store.upsert(3);
    store.set_position(3, {0, 0, 0}, 1000);
    store.set_position(3, {10, 0, 0}, 1100); // 10-unit move over 100ms

    // Exactly at the previous snapshot time: full previous position.
    vec3 p0 = store.interpolated_position(3, 1000, 0.f);
    OBS_CHECK_LT(std::abs(p0.x - 0.f), 0.001f);
    // Exactly at the newest snapshot: full new position.
    vec3 p1 = store.interpolated_position(3, 1100, 0.f);
    OBS_CHECK_LT(std::abs(p1.x - 10.f), 0.001f);
    // Halfway: interpolated at the midpoint.
    vec3 hm = store.interpolated_position(3, 1050, 0.f);
    OBS_CHECK_LT(std::abs(hm.x - 5.f), 0.001f);

    // With a 100ms interpolation delay the rendered position trails the
    // newest snapshot: at now=1100 the client renders the state at time 1000
    // (the previous snapshot), at now=1150 the midpoint, at now=1200 the
    // newest position.
    vec3 delayed = store.interpolated_position(3, 1100, 100.f);
    OBS_CHECK_LT(std::abs(delayed.x - 0.f), 0.001f);
    vec3 mid = store.interpolated_position(3, 1150, 100.f);
    OBS_CHECK_LT(std::abs(mid.x - 5.f), 0.001f);
    vec3 caught = store.interpolated_position(3, 1200, 100.f);
    OBS_CHECK_LT(std::abs(caught.x - 10.f), 0.001f);

    // Unknown entity yields zero vector.
    vec3 missing = store.interpolated_position(999, 1100, 0.f);
    OBS_CHECK_EQ(missing.x, 0.f);
}

OBS_TEST(entity_store_all_returns_every_entity) {
    EntityStore store;
    store.upsert(1);
    store.upsert(2);
    store.upsert(3);
    std::vector<const Entity*> all = store.all();
    OBS_CHECK_EQ(all.size(), 3u);
    store.remove(2);
    all = store.all();
    OBS_CHECK_EQ(all.size(), 2u);
}
