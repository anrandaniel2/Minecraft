#include "engine/core/test/test.h"
#include "gameplay/physics/collision.h"
#include "gameplay/player/player.h"
#include "gameplay/interaction/block_interaction.h"
#include "gameplay/inventory/inventory.h"
#include "world/meshing/terrain_vertex.h"
#include "world/streaming/chunk_manager.h"
#include "world/blocks/block_registry.h"

#include <cmath>

using namespace obsidian::gameplay;
using namespace obsidian::world;
using obsidian::math::AABB;
using obsidian::math::vec3;

namespace {
ChunkManager& phys_world() {
    static ChunkManager mgr;
    return mgr;
}
void build_platform(ChunkManager& mgr, int cx, int cz, int floorY) {
    ChunkColumn& c = mgr.get_or_create(cx, cz);
    c.set_residency(ChunkResidency::Resident);
    for (int lx = 0; lx < 16; ++lx)
        for (int lz = 0; lz < 16; ++lz)
            c.set_block_at(cx * 16 + lx, floorY, cz * 16 + lz,
                           BlockRegistry::instance().runtimeId("minecraft:stone"));
}
} // namespace

OBS_TEST(collision_land_on_floor_and_slide_walls) {
    auto& reg = BlockRegistry::instance();
    reg.loadDefaults();
    auto& mgr = phys_world();
    build_platform(mgr, 10, 10, 79);

    // Body floating above the floor falls and rests exactly on top (y=80).
    AABB body{{160.5f, 82.0f, 160.5f}, {161.1f, 83.8f, 161.1f}};
    MoveResult r = move_aabb(mgr, body, vec3{0, -10.0f, 0});
    OBS_CHECK(r.hitY);
    OBS_CHECK(r.onGround);
    OBS_CHECK_LT(std::abs(r.finalBox.min.y - 80.0f), 1e-4f);

    // Slide along a wall: X blocked, Z free. Build a wall at x=155.
    ChunkColumn& wc = mgr.get_or_create(9, 10);
    wc.set_residency(ChunkResidency::Resident);
    for (int y = 80; y < 84; ++y)
        for (int lz = 0; lz < 16; ++lz)
            wc.set_block_at(155, y, 160 + lz, reg.runtimeId("minecraft:stone"));
    AABB b2{{156.5f, 80.0f, 160.5f}, {157.1f, 81.8f, 161.1f}};
    MoveResult r2 = move_aabb(mgr, b2, vec3{-2.0f, 0.0f, 1.0f});
    OBS_CHECK(r2.hitX);
    OBS_CHECK(!r2.hitZ);
    OBS_CHECK_LT(std::abs(r2.finalBox.min.x - 156.0f), 1e-4f); // flush against wall
    OBS_CHECK_LT(std::abs(r2.finalBox.min.z - 161.5f), 1e-4f);
}

OBS_TEST(collision_no_tunneling_at_high_speed) {
    auto& reg = BlockRegistry::instance();
    reg.loadDefaults();
    auto& mgr = phys_world();
    build_platform(mgr, 11, 11, 79); // floor top at y=80

    // Falling 20 blocks in one move must land ON the floor, not through it.
    AABB body{{176.5f, 100.0f, 176.5f}, {177.1f, 101.8f, 177.1f}};
    MoveResult r = move_aabb(mgr, body, vec3{0, -20.0f, 0});
    OBS_CHECK(r.onGround);
    OBS_CHECK_LT(std::abs(r.finalBox.min.y - 80.0f), 1e-4f);
    // And the resting state must not collide.
    OBS_CHECK(!box_collides(mgr, r.finalBox));
}

OBS_TEST(player_walk_speed_and_gravity) {
    auto& reg = BlockRegistry::instance();
    reg.loadDefaults();
    auto& mgr = phys_world();
    build_platform(mgr, 12, 12, 79); // top at y=80

    Player p(mgr);
    p.correct_from_server({192.5f, 80.0f, 192.5f});
    p.set_rotation(0.0f, 0.0f); // facing +Z

    // Settle onto the ground first (one idle tick).
    PlayerInput settle;
    p.tick(settle, 1.0f / 20.0f);
    OBS_CHECK(p.on_ground());

    // Walk forward for 1 second at 20 ticks/sec.
    PlayerInput in;
    in.moveForward = 1.0f;
    for (int i = 0; i < 20; ++i) p.tick(in, 1.0f / 20.0f);
    // Standing on ground, full control => ~walk speed.
    float dist = p.position().z - 192.5f;
    OBS_CHECK(dist > 3.5f && dist < 5.0f);
    OBS_CHECK(p.on_ground());
    OBS_CHECK_LT(std::abs(p.position().y - 80.0f), 1e-4f);

    // Gravity: teleported to the air, ticks without input fall back down.
    p.correct_from_server({193.5f, 84.0f, 192.5f});
    PlayerInput idle;
    for (int i = 0; i < 30; ++i) p.tick(idle, 1.0f / 20.0f);
    OBS_CHECK_LT(std::abs(p.position().y - 80.0f), 0.2f);
    OBS_CHECK(p.on_ground());
}

OBS_TEST(player_jump_and_sneak_eye) {
    auto& reg = BlockRegistry::instance();
    reg.loadDefaults();
    auto& mgr = phys_world();
    build_platform(mgr, 13, 13, 79);

    Player p(mgr);
    p.correct_from_server({208.5f, 80.0f, 208.5f});
    // Settle first.
    PlayerInput settle;
    p.tick(settle, 1.0f / 20.0f);

    // Jump: apex should clear one block and land again.
    PlayerInput jump;
    jump.jump = true;
    float maxY = p.position().y;
    for (int i = 0; i < 60; ++i) {
        p.tick(i == 0 ? jump : settle, 1.0f / 20.0f);
        maxY = std::max(maxY, p.position().y);
    }
    OBS_CHECK(maxY > 81.0f && maxY < 82.5f);
    OBS_CHECK_LT(std::abs(p.position().y - 80.0f), 1e-3f);
    OBS_CHECK_LT(std::abs(p.eye_position().y - (p.position().y + kEyeHeight)), 1e-5f);

    // Sneak lowers the eye but not the feet.
    PlayerInput sneak;
    sneak.sneak = true;
    p.tick(sneak, 1.0f / 20.0f);
    OBS_CHECK(p.sneaking());
    OBS_CHECK_LT(std::abs(p.eye_position().y - (p.position().y + kSneakEyeHeight)), 1e-5f);
}

OBS_TEST(raycast_hits_top_face_and_diagonal) {
    auto& reg = BlockRegistry::instance();
    reg.loadDefaults();
    auto& mgr = phys_world();
    build_platform(mgr, 14, 14, 79); // top at y=80

    // Straight down from above the floor center.
    auto hit = raycast_blocks(mgr, {224.5f, 84.0f, 224.5f}, {0, -1, 0}, 10.0f);
    OBS_REQUIRE(hit.has_value());
    OBS_CHECK_EQ(hit->x, 224);
    OBS_CHECK_EQ(hit->y, 79);
    OBS_CHECK_EQ(hit->z, 224);
    OBS_CHECK_EQ(hit->face, FACE_UP);
    OBS_CHECK_LT(std::abs(hit->distance - 4.0f), 1e-4f);
    OBS_CHECK_LT(std::abs(hit->normal.y - 1.0f), 1e-5f);

    // Diagonal ray hitting a built pillar.
    ChunkColumn& c = mgr.get_or_create(14, 14);
    for (int y = 80; y < 84; ++y)
        c.set_block_at(224, y, 228, reg.runtimeId("minecraft:stone"));
    vec3 dir = vec3{0.0f, -0.4f, 1.0f}.normalized();
    auto hit2 = raycast_blocks(mgr, {224.5f, 82.0f, 224.5f}, dir, 12.0f);
    OBS_REQUIRE(hit2.has_value());
    OBS_CHECK_EQ(hit2->x, 224);
    OBS_CHECK(hit2->y >= 80 && hit2->y <= 83);
    OBS_CHECK_EQ(hit2->z, 228);

    // Ray into the sky misses.
    auto miss = raycast_blocks(mgr, {224.5f, 84.0f, 224.5f}, {0, 1, 0}, 50.0f);
    OBS_CHECK(!miss.has_value());
}

OBS_TEST(block_breaker_progress_by_hardness) {
    auto& reg = BlockRegistry::instance();
    reg.loadDefaults();
    auto& mgr = phys_world();
    build_platform(mgr, 15, 15, 79);
    ChunkColumn& c = mgr.get_or_create(15, 15);
    c.set_block_at(240, 80, 240, reg.runtimeId("minecraft:stone"));     // hardness 1.5
    c.set_block_at(241, 80, 240, reg.runtimeId("minecraft:bedrock"));   // -1 unbreakable

    BlockBreaker breaker(mgr);
    auto hit = raycast_blocks(mgr, {240.5f, 82.0f, 240.5f}, {0, -1, 0}, 5.0f);
    OBS_REQUIRE(hit.has_value());
    // Stone takes 1.5*1.5 = 2.25s: after 1s ~44% progress.
    float p1 = breaker.mine(*hit, 1.0f, true);
    OBS_CHECK(p1 > 0.3f && p1 < 0.6f);
    float p2 = breaker.mine(*hit, 1.3f, true);
    OBS_CHECK(p2 >= 1.0f);
    OBS_CHECK(breaker.ready_to_break());

    // Bedrock never progresses.
    BlockBreaker b2(mgr);
    BlockHit bedrockHit{241, 80, 240, FACE_UP, vec3{0, 1, 0}, 2.0f};
    float pb = b2.mine(bedrockHit, 10.0f, true);
    OBS_CHECK_EQ(pb, 0.0f);

    // Not mining resets progress.
    float pr = b2.mine(bedrockHit, 0.1f, false);
    OBS_CHECK_EQ(pr, 0.0f);
}

OBS_TEST(inventory_stacks_hotbar_and_remove) {
    auto& reg = BlockRegistry::instance();
    reg.loadDefaults();
    uint32_t stone = reg.runtimeId("minecraft:stone");
    uint32_t dirt = reg.runtimeId("minecraft:dirt");
    uint32_t stick = reg.runtimeId("minecraft:stick");

    Inventory inv;
    int left = inv.add({stone, 100});
    OBS_CHECK_EQ(left, 0);
    OBS_CHECK_EQ(inv.slot(0).count, 64); // hotbar fills first
    OBS_CHECK_EQ(inv.slot(1).count, 36);
    OBS_CHECK_EQ(inv.count(stone), 100);

    OBS_CHECK_EQ(inv.add({dirt, 65}), 0); // one full + one partial stack
    OBS_CHECK_EQ(inv.slot(2).count, 64);
    OBS_CHECK_EQ(inv.slot(3).count, 1);

    OBS_CHECK_EQ(inv.remove(stone, 70), 70);
    OBS_CHECK_EQ(inv.count(stone), 30);
    OBS_CHECK_EQ(inv.remove(stone, 100), 30); // only 30 existed
    OBS_CHECK_EQ(inv.count(stone), 0);

    // Hotbar cycling wraps in both directions.
    inv.cycle_hotbar(1);
    OBS_CHECK_EQ(inv.selected_hotbar(), 1);
    inv.cycle_hotbar(-2);
    OBS_CHECK_EQ(inv.selected_hotbar(), 8);
    inv.cycle_hotbar(1);
    OBS_CHECK_EQ(inv.selected_hotbar(), 0);

    // Held item follows selection.
    OBS_CHECK_EQ(inv.add({stick, 5}), 0);
    OBS_CHECK_EQ(inv.held().itemId, stick);
    OBS_CHECK_EQ(inv.held().count, 5);
}

OBS_TEST(crafting_shaped_anchored_and_shapeless) {
    auto& reg = BlockRegistry::instance();
    reg.loadDefaults();
    RecipeBook book;
    book.loadDefaults([](const char* n) { return BlockRegistry::instance().runtimeId(n); });
    uint32_t planks = reg.runtimeId("minecraft:oak_planks");
    uint32_t log = reg.runtimeId("minecraft:oak_log");
    uint32_t stick = reg.runtimeId("minecraft:stick");
    uint32_t cobble = reg.runtimeId("minecraft:cobblestone");
    uint32_t dirt = reg.runtimeId("minecraft:dirt");
    OBS_CHECK(planks != 0);
    OBS_CHECK(stick != 0);

    // Shapeless log->planks in a 3x3 grid, anchored off-center.
    std::vector<ItemStack> grid(9);
    grid[4] = {log, 1};
    const Recipe* r = book.match(grid, 3);
    OBS_REQUIRE(r != nullptr);
    OBS_CHECK_EQ(r->result.itemId, planks);
    OBS_CHECK_EQ(r->result.count, 4);

    // Sticks: 1x2 pattern inside a 2x2 grid.
    std::vector<ItemStack> g2(4);
    g2[0] = {planks, 1};
    g2[2] = {planks, 1};
    const Recipe* s = book.match(g2, 2);
    OBS_REQUIRE(s != nullptr);
    OBS_CHECK_EQ(s->result.itemId, stick);
    OBS_CHECK_EQ(s->result.count, 4);

    // Furnace needs 3x3 -> must fail in a 2x2 grid even with enough cobble.
    std::vector<ItemStack> g3(4);
    for (auto& cell : g3) cell = {cobble, 1};
    OBS_CHECK(book.match(g3, 2) == nullptr);

    // Furnace matches in 3x3.
    std::vector<ItemStack> g4(9);
    for (int i : {0, 1, 2, 3, 5, 6, 7, 8}) g4[i] = {cobble, 1};
    const Recipe* f = book.match(g4, 3);
    OBS_REQUIRE(f != nullptr);
    OBS_CHECK_EQ(f->result.itemId, reg.runtimeId("minecraft:furnace"));

    // Shapeless with an extra item does NOT match.
    std::vector<ItemStack> g5(9);
    g5[0] = {log, 1};
    g5[1] = {dirt, 1};
    OBS_CHECK(book.match(g5, 3) == nullptr);

    // Pickaxe "PPP"," S "," S " spans the whole 3x3 (exact layout):
    // row0: cells 0,1,2 planks; row1: cell 4 stick; row2: cell 7 stick.
    std::vector<ItemStack> g7(9);
    g7[0] = {planks, 1}; g7[1] = {planks, 1}; g7[2] = {planks, 1};
    g7[4] = {stick, 1};  g7[7] = {stick, 1};
    const Recipe* pk = book.match(g7, 3);
    OBS_REQUIRE(pk != nullptr);
    OBS_CHECK_EQ(pk->result.itemId, reg.runtimeId("minecraft:wooden_pickaxe"));
    OBS_CHECK_EQ(pk->result.durability, 59);

    // 1-wide sticks pattern found at an offset anchor inside 3x3 (cells 4,7).
    std::vector<ItemStack> g6(9);
    g6[4] = {planks, 1};
    g6[7] = {planks, 1};
    const Recipe* sk = book.match(g6, 3);
    OBS_REQUIRE(sk != nullptr);
    OBS_CHECK_EQ(sk->result.itemId, stick);
}
