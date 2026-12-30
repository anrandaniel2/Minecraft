#include "test_framework.hpp"

#include "../src/gameplay/camera.hpp"
#include "../src/gameplay/crafting.hpp"
#include "../src/gameplay/entities.hpp"
#include "../src/gameplay/interaction.hpp"
#include "../src/gameplay/inventory.hpp"
#include "../src/gameplay/items.hpp"
#include "../src/gameplay/player_physics.hpp"
#include "../src/gameplay/prediction.hpp"
#include "../src/gameplay/raycast.hpp"
#include "../src/world/chunk_store.hpp"

using namespace obsidian;

namespace {

struct Fixture {
    BlockRegistry blocks = make_builtin_registry();
    ChunkStore store{blocks};
    ChunkStoreSampler sampler{store, 0, 1};
    ChunkCollisionWorld collision{sampler, blocks};
    uint32_t stone() { return blocks.canonical_id("minecraft:stone"); }
    uint32_t dirt() { return blocks.canonical_id("minecraft:dirt"); }
    void flat_floor(int32_t top_y = 63, int32_t extent = 24) {
        for (int32_t x = -extent; x < extent; ++x)
            for (int32_t z = -extent; z < extent; ++z)
                for (int32_t y = top_y - 3; y <= top_y; ++y)
                    store.set_block(0, x, y, z, stone());
    }
    PlayerState spawn(double x, double y, double z) {
        PlayerState p;
        p.position = {x, y, z};
        return p;
    }
    void settle(PlayerState& p, const CollisionWorld& world, int ticks = 30) {
        PlayerSimulator sim;
        for (int i = 0; i < ticks; ++i) sim.tick(p, MovementInput{}, world);
    }
};

double walk_displacement(Fixture& fx, bool sprint, bool sneak) {
    PlayerSimulator sim;
    PlayerState p = fx.spawn(0.5, 64.0, 0.5);
    fx.settle(p, fx.collision);
    double start_z = p.position.z;
    for (int i = 0; i < 100; ++i) {
        MovementInput in;
        in.forward = 1.0;
        in.sprinting = sprint;
        in.sneaking = sneak;
        sim.tick(p, in, fx.collision);
    }
    return p.position.z - start_z;
}

} // namespace

void run_gameplay_tests() {
    // --- gravity + landing ---------------------------------------------------
    {
        Fixture fx;
        fx.flat_floor();
        PlayerSimulator sim;
        PlayerState p = fx.spawn(0.5, 70.0, 0.5);
        for (int i = 0; i < 120 && !p.on_ground; ++i) sim.tick(p, MovementInput{}, fx.collision);
        CHECK(p.on_ground);
        CHECK_NEAR(p.position.y, 64.0, 0.01);
    }
    // --- jump clears ~1.25 blocks ---------------------------------------------
    {
        Fixture fx;
        fx.flat_floor();
        PlayerSimulator sim;
        PlayerState p = fx.spawn(0.5, 64.0, 0.5);
        fx.settle(p, fx.collision);
        double max_y = p.position.y;
        for (int i = 0; i < 40; ++i) {
            MovementInput in;
            in.jump_pressed = (i == 0);
            in.jumping = (i < 5);
            sim.tick(p, in, fx.collision);
            max_y = std::max(max_y, p.position.y);
        }
        CHECK(max_y > 65.1); // clears a full block (feet above 65)
        CHECK(p.on_ground);
    }
    // --- sprint faster than walk; sneak slower ---------------------------------
    {
        Fixture fx;
        fx.flat_floor();
        double walk = walk_displacement(fx, false, false);
        double sprint = walk_displacement(fx, true, false);
        double sneak = walk_displacement(fx, false, true);
        CHECK(walk > 5.0);
        CHECK(sprint > walk * 1.15);
        CHECK(sneak < walk * 0.6);
    }
    // --- wall stops movement ------------------------------------------------------
    {
        Fixture fx;
        fx.flat_floor();
        for (int32_t x = -2; x <= 2; ++x)
            for (int32_t y = 64; y <= 66; ++y) fx.store.set_block(0, x, y, 6, fx.stone());
        PlayerSimulator sim;
        PlayerState p = fx.spawn(0.5, 64.0, 0.5);
        fx.settle(p, fx.collision);
        for (int i = 0; i < 120; ++i) {
            MovementInput in;
            in.forward = 1.0;
            sim.tick(p, in, fx.collision);
        }
        CHECK(p.position.z < 6.0);
        CHECK(p.position.z > 5.0); // pressed against the wall (6 - half width 0.3 = 5.7)
    }
    // --- step assist onto a slab -----------------------------------------------------
    {
        Fixture fx;
        fx.flat_floor();
        uint32_t slab = fx.blocks.canonical_id("minecraft:stone_slab");
        for (int32_t x = -2; x <= 2; ++x)
            for (int32_t z = 2; z <= 5; ++z) fx.store.set_block(0, x, 64, z, slab);
        PlayerSimulator sim;
        PlayerState p = fx.spawn(0.5, 64.0, 0.5);
        fx.settle(p, fx.collision);
        double slab_y = 0.0;
        for (int i = 0; i < 60; ++i) {
            MovementInput in;
            in.forward = 1.0;
            sim.tick(p, in, fx.collision);
            if (p.position.z > 3.0 && p.position.z < 5.5)
                slab_y = std::max(slab_y, p.position.y); // while on the slab band
        }
        CHECK(p.position.z > 3.0);        // crossed onto the slab band
        CHECK(slab_y >= 64.4);            // stood on slab top while crossing
    }
    // --- swimming ----------------------------------------------------------------------
    {
        Fixture fx;
        fx.flat_floor();
        uint32_t water = fx.blocks.canonical_id("minecraft:water");
        for (int32_t x = -3; x <= 3; ++x)
            for (int32_t z = -3; z <= 3; ++z)
                for (int32_t y = 64; y <= 66; ++y) fx.store.set_block(0, x, y, z, water);
        PlayerSimulator sim;
        PlayerState p = fx.spawn(0.5, 66.0, 0.5);
        bool saw_water = false;
        float min_velocity_y = 0.0f;
        for (int i = 0; i < 80; ++i) {
            sim.tick(p, MovementInput{}, fx.collision);
            saw_water = saw_water || p.in_water;
            min_velocity_y = std::min(min_velocity_y, static_cast<float>(p.velocity.y));
        }
        CHECK(saw_water);
        CHECK(min_velocity_y > -0.6f); // water drag cushions the fall
        // Held jump swims upward.
        double y_before = p.position.y;
        for (int i = 0; i < 30; ++i) {
            MovementInput in;
            in.jumping = true;
            sim.tick(p, in, fx.collision);
        }
        CHECK(p.position.y > y_before);
    }
    // --- flying ---------------------------------------------------------------------------
    {
        Fixture fx;
        fx.flat_floor();
        PlayerSimulator sim;
        PlayerState p = fx.spawn(0.5, 64.0, 0.5);
        MovementInput in;
        in.mode = MovementMode::Flying;
        in.jumping = true;
        for (int i = 0; i < 20; ++i) sim.tick(p, in, fx.collision);
        CHECK(p.position.y > 65.0);
        in.jumping = false;
        in.sneaking = true;
        double y_before = p.position.y;
        for (int i = 0; i < 20; ++i) sim.tick(p, in, fx.collision);
        CHECK(p.position.y < y_before);
    }
    // --- climbable ladder ----------------------------------------------------------------------
    {
        Fixture fx;
        fx.flat_floor();
        uint32_t ladder = fx.blocks.canonical_id("minecraft:ladder");
        for (int32_t y = 64; y <= 70; ++y) fx.store.set_block(0, 0, y, 0, ladder);
        PlayerSimulator sim;
        PlayerState p = fx.spawn(0.5, 64.0, 0.5);
        fx.settle(p, fx.collision);
        for (int i = 0; i < 40; ++i) {
            MovementInput in;
            in.jumping = true;
            sim.tick(p, in, fx.collision);
        }
        CHECK(p.position.y > 66.0);
    }
    // --- raycast -----------------------------------------------------------------------------------
    {
        Fixture fx;
        fx.flat_floor();
        PlayerSimulator sim;
        PlayerState p = fx.spawn(0.5, 64.0, 0.5);
        fx.settle(p, fx.collision);
        fx.store.set_block(0, 0, 65, 5, fx.stone());
        Vec3 eye = p.position + Vec3{0, 1.62, 0};
        Vec3 look = view_direction(0.0f, 0.0f); // +Z at yaw 0
        auto hit = raycast_blocks(fx.collision, eye, look, 6.0);
        CHECK(hit.has_value());
        if (hit) {
            CHECK(hit->block == IVec3({0, 65, 5}));
            CHECK(hit->face_normal == IVec3({0, 0, -1}));
        }
        auto miss = raycast_blocks(fx.collision, eye, view_direction(-90.0f, 0.0f), 6.0);
        CHECK(!miss.has_value()); // straight up: nothing within reach
    }
    // --- mining timings --------------------------------------------------------------------------------
    {
        Fixture fx;
        auto items = make_builtin_items(fx.blocks.all_blocks());
        uint32_t stone = fx.stone();
        uint32_t hand = items.empty_id();
        uint32_t pick = items.id_for("minecraft:stone_pickaxe");
        CHECK(ticks_to_break(fx.blocks, items, stone, hand, false) == 45);
        CHECK(ticks_to_break(fx.blocks, items, stone, pick, false) == 12);
        CHECK(ticks_to_break(fx.blocks, items, stone, hand, true) == 0);
        uint32_t bedrock = fx.blocks.canonical_id("minecraft:bedrock");
        CHECK(ticks_to_break(fx.blocks, items, bedrock, pick, false) == -1);

        MiningController miner(fx.blocks, items, false);
        fx.store.set_block(0, 3, 64, 3, stone);
        std::optional<uint32_t> broken;
        for (int i = 0; i < 44 && !broken; ++i) broken = miner.tick_mining(fx.store, 0, {3, 64, 3}, hand);
        CHECK(!broken.has_value());
        broken = miner.tick_mining(fx.store, 0, {3, 64, 3}, hand);
        CHECK(broken.has_value());
    }
    // --- place/break interactions -------------------------------------------------------------------------
    {
        Fixture fx;
        auto items = make_builtin_items(fx.blocks.all_blocks());
        fx.flat_floor();
        uint32_t dirt = fx.dirt();
        auto placed = place_block(fx.store, 0, {1, 64, 1}, dirt);
        CHECK(placed.applied);
        CHECK(fx.store.block_at(0, 1, 64, 1) == dirt);
        auto blocked = place_block(fx.store, 0, {1, 63, 1}, dirt);
        CHECK(!blocked.applied); // occupied by floor
        auto broken = break_block(fx.store, 0, {1, 64, 1}, fx.blocks, items, true);
        CHECK(broken.applied);
        CHECK(fx.store.block_at(0, 1, 64, 1) == fx.blocks.air_id());
        CHECK(!broken.drop.empty());
    }
    // --- inventory -----------------------------------------------------------------------------------------
    {
        Fixture fx;
        auto items = make_builtin_items(fx.blocks.all_blocks());
        Inventory inventory(items);
        uint32_t stone_item = items.id_for("minecraft:stone");
        ItemStack remainder = inventory.add_stack(ItemStack{stone_item, 70, 0});
        CHECK(remainder.empty());
        CHECK(inventory.slot(0).count == 64);
        CHECK(inventory.slot(1).count == 6);
        CHECK(inventory.count_item(stone_item) == 70);
        CHECK(inventory.remove_item(stone_item, 65) == 65);
        CHECK(inventory.count_item(stone_item) == 5);
        inventory.select(1);
        CHECK(inventory.held().count == 5); // removal drains the first slot first
        inventory.add_stack(ItemStack{stone_item, 3, 0});
        CHECK(inventory.consume_held(2));
        CHECK(inventory.held().count == 6);
    }
    // --- crafting --------------------------------------------------------------------------------------------
    {
        Fixture fx;
        auto items = make_builtin_items(fx.blocks.all_blocks());
        auto recipes = make_builtin_recipes(items);
        auto stack = [&](const char* name, uint8_t n = 1) {
            return std::optional<ItemStack>(ItemStack{items.id_for(name), n, 0});
        };
        // shapeless: log -> 4 planks
        std::array<std::optional<ItemStack>, 9> grid{};
        grid[4] = stack("minecraft:oak_log");
        auto out = recipes.craft_from(grid);
        CHECK(out.has_value());
        if (out) {
            CHECK(out->item == items.id_for("minecraft:oak_planks"));
            CHECK(out->count == 4);
        }
        // shaped: two planks vertical -> 4 sticks
        grid.fill(std::nullopt);
        grid[1] = stack("minecraft:oak_planks");
        grid[4] = stack("minecraft:oak_planks");
        out = recipes.craft_from(grid);
        CHECK(out.has_value());
        if (out) CHECK(out->item == items.id_for("minecraft:stick"));
        // stone pickaxe pattern
        grid.fill(std::nullopt);
        grid[0] = stack("minecraft:cobblestone");
        grid[1] = stack("minecraft:cobblestone");
        grid[2] = stack("minecraft:cobblestone");
        grid[4] = stack("minecraft:stick");
        grid[7] = stack("minecraft:stick");
        out = recipes.craft_from(grid);
        CHECK(out.has_value());
        if (out) CHECK(out->item == items.id_for("minecraft:stone_pickaxe"));
        // torch: coal over stick
        grid.fill(std::nullopt);
        grid[4] = stack("minecraft:coal");
        grid[7] = stack("minecraft:stick");
        out = recipes.craft_from(grid);
        CHECK(out.has_value());
        if (out) {
            CHECK(out->item == items.id_for("minecraft:torch"));
            CHECK(out->count == 4);
        }
        // furnace smelting
        auto smelted = recipes.smelt(items.id_for("minecraft:cobblestone"));
        CHECK(smelted.has_value());
        // wrong grid -> nothing
        grid.fill(std::nullopt);
        grid[0] = stack("minecraft:dirt");
        CHECK(!recipes.craft_from(grid).has_value());
    }
    // --- prediction replay ------------------------------------------------------------------------------------
    {
        Fixture fx;
        fx.flat_floor();
        PlayerSimulator sim;
        PredictionHistory history(64);
        PlayerState p = fx.spawn(0.5, 64.0, 0.5);
        fx.settle(p, fx.collision);
        const uint64_t base_tick = p.tick;
        history.record(p, MovementInput{});
        for (int i = 0; i < 10; ++i) {
            MovementInput in;
            in.forward = 1.0;
            sim.tick(p, in, fx.collision);
            history.record(p, in);
        }
        auto at5 = history.at(base_tick + 5);
        CHECK(at5.has_value());
        PlayerState corrected = at5->state_after;
        corrected.position.x += 2.0; // server says we were 2 blocks over
        auto replayed = history.rewind_and_replay(base_tick + 5, corrected, fx.collision);
        CHECK(replayed.has_value());
        if (replayed) {
            CHECK(replayed->tick == p.tick);
            CHECK(replayed->position.x > p.position.x + 1.5);
            CHECK(PredictionHistory::mispredict_distance(p, *replayed) > 1.5);
        }
        CHECK(!history.rewind_and_replay(base_tick + 9999, corrected, fx.collision).has_value());
    }
    // --- entities --------------------------------------------------------------------------------------------------
    {
        EntityStore entities;
        entities.spawn(1, "minecraft:zombie", {1, 64, 2}, 90.0f);
        entities.spawn(2, "minecraft:pig", {10, 64, 10});
        CHECK(entities.size() == 2);
        entities.apply_move(1, {2, 64, 3}, 100.0f, 0.0f, true);
        const Entity* zombie = entities.find(1);
        CHECK(zombie != nullptr);
        if (zombie) {
            Vec3 mid = zombie->render_position(0.5f);
            CHECK_NEAR(mid.x, 1.5, 1e-6);
            CHECK_NEAR(mid.z, 2.5, 1e-6);
        }
        entities.set_metadata(1, 0, MetadataValue::of_int(7));
        CHECK(zombie->metadata.at(0).integer == 7);
        auto near = entities.query_radius({0, 64, 0}, 5.0, 1.0f);
        CHECK(near.size() == 1);
        CHECK(near[0]->id == 1);
        entities.tick_animations(0.05);
        CHECK(zombie->animation_time > 0.0f);
        CHECK(entity_dimensions("minecraft:zombie") == std::make_pair(0.6, 1.95));
        CHECK(entities.remove(1));
        CHECK(entities.find(1) == nullptr);
    }
    // --- camera ------------------------------------------------------------------------------------------------------
    {
        Fixture fx;
        fx.flat_floor();
        PlayerState p = fx.spawn(0.5, 64.0, 0.5);
        Camera camera;
        Vec3 eye = camera.eye_position(p, &fx.collision);
        CHECK_NEAR(eye.y, 64.0 + 1.62, 0.001);
        camera.mode = CameraMode::ThirdPersonBack;
        // Wall behind the camera clamps third-person distance.
        for (int32_t x = -2; x <= 2; ++x)
            for (int32_t y = 64; y <= 67; ++y) fx.store.set_block(0, x, y, -3, fx.stone());
        Vec3 third = camera.eye_position(p, &fx.collision);
        CHECK(third.z > -3.0); // did not pass through the wall at z=-3
        Mat4 view = camera.view_matrix(p, &fx.collision);
        CHECK(view.m[0] != 0.0f || view.m[5] != 0.0f);
    }
}
