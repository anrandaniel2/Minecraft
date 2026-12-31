#pragma once
#include "core/Math.h"
#include "game/Physics.h"
#include "world/World.h"
#include "net/Packets.h"
#include <string>
#include <vector>

namespace obsidian::game {

struct PlayerActions {
    PlayerPhysicsState physics;
    bool breakActive = false;      // start-break in progress
    int breakStartTick = 0;
    int breakDuration = 0;
    float cursorX = 0.5f, cursorY = 0.5f;
    bool placing = false, attacking = false, usingItem = false, openingContainer = false;
    int breakBlockId = 0;
    IVec3 lookAtBlock{0, 0, 0};
    int selectedSlot = 0;
    std::vector<net::ItemStack> hotbar{9};
    int authPacketTick = 0;
    Vec3 handPosition{0, 0, 0};
    Vec3 clickedPosition{0, 0, 0};
};

struct BlockTarget {
    bool valid = false;
    Vec3 pos;          // block position of the targeted face
    IVec3 block;       // integer block position
    int face = 0;
    Vec3 hitPoint;
};

class Interaction {
public:
    static BlockTarget raycast(const world::World& world, const Vec3& origin, const Vec3& dir, float reach);
    static void blockPlace(world::World& world, const BlockTarget& target, uint32_t runtimeId);
    static void blockBreak(world::World& world, const BlockTarget& target);
    static void updateBreak(PlayerActions& actions, world::World& world, int tick, float dt);
    static void buildUseItem(const PlayerActions& actions, const BlockTarget& target, net::InventoryTransaction& out);
    static bool canBreak(const world::World& world, IVec3 pos, int tick, const PlayerActions& actions);
};

} // namespace obsidian::game
