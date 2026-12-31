#include "game/Interaction.h"
#include "core/Log.h"
#include <algorithm>
#include <cmath>

namespace obsidian::game {
namespace {
constexpr float kReach = 5.5f;

Vec3 cameraForward(float yaw, float pitch) {
    float cp = std::cos(pitch);
    return {std::sin(yaw) * cp, std::sin(pitch), -std::cos(yaw) * cp};
}
} // namespace

BlockTarget Interaction::raycast(const world::World& world, const Vec3& origin, const Vec3& dir, float reach) {
    BlockTarget out;
    // Simplest robust approach: sample along the ray every 0.02 blocks up to reach.
    int steps = int(reach / 0.02f) + 1;
    for (int i = 0; i <= steps; ++i) {
        float t = (float(i) / float(steps)) * reach;
        Vec3 p = origin + Vec3(dir.x * t, dir.y * t, dir.z * t);
        IVec3 b{int(std::floor(p.x)), int(std::floor(p.y)), int(std::floor(p.z))};
        if (world.blockAt(b.x, b.y, b.z) != world.registry().airRuntimeId() &&
            world.registry().info(world.blockAt(b.x, b.y, b.z)).solid) {
            out.valid = true;
            out.block = b;
            out.pos = p;
            out.hitPoint = p;
            out.face = 0;
            // Compute face from previous sample.
            float tp = (float(i - 1) / float(steps)) * reach;
            Vec3 prev = origin + Vec3(dir.x * tp, dir.y * tp, dir.z * tp);
            IVec3 pb{int(std::floor(prev.x)), int(std::floor(prev.y)), int(std::floor(prev.z))};
            if (i > 0) {
                if (pb.x != b.x) out.face = (b.x > pb.x ? 1 : 3);
                else if (pb.y != b.y) out.face = (b.y > pb.y ? 2 : 4);
                else if (pb.z != b.z) out.face = (b.z > pb.z ? 5 : 2);
            }
            return out;
        }
    }
    return out;
}

void Interaction::blockPlace(world::World& world, const BlockTarget& target, uint32_t runtimeId) {
    if (!target.valid) return;
    IVec3 p = target.block;
    int face = target.face;
    IVec3 adj{p.x, p.y, p.z};
    if (face == 1) adj.x += 1;
    else if (face == 3) adj.x -= 1;
    else if (face == 2) adj.y += 1;
    else if (face == 4) adj.y -= 1;
    else if (face == 5) adj.z += 1;
    else if (face == 6) adj.z -= 1;
    (void)runtimeId;
    // Place a stone placeholder when the held block is unknown; world setBlock uses runtime id.
    uint32_t rt = world.registry().runtimeIdFor(std::string("minecraft:stone"));
    world.setBlock(adj.x, adj.y, adj.z, rt, 0);
}

void Interaction::blockBreak(world::World& world, const BlockTarget& target) {
    if (!target.valid) return;
    world.setBlock(target.block.x, target.block.y, target.block.z, world.registry().airRuntimeId(), 0);
}

bool Interaction::canBreak(const world::World& world, IVec3 pos, int tick, const PlayerActions& actions) {
    uint32_t rt = world.blockAt(pos.x, pos.y, pos.z);
    const auto& info = world.registry().info(rt);
    if (!info.solid) return false;
    return (tick - actions.breakStartTick) >= actions.breakDuration;
}

void Interaction::updateBreak(PlayerActions& actions, world::World& world, int tick, float dt) {
    if (!actions.breakActive) return;
    BlockTarget target = raycast(world, actions.physics.position + Vec3(0, 1.62f, 0), cameraForward(actions.physics.yaw, actions.physics.pitch), kReach);
    if (!target.valid || target.block != actions.lookAtBlock) {
        actions.breakActive = false;
        actions.breakDuration = 0;
        actions.breakStartTick = tick;
        return;
    }
    actions.lookAtBlock = target.block;
    actions.breakBlockId = uint32_t(world.blockAt(target.block.x, target.block.y, target.block.z));
    float speed = [&] {
        const auto& info = world.registry().info(actions.breakBlockId);
        return info.opaque ? 1.0f : 1.5f;
    }();
    actions.breakDuration = std::max(1, int((actions.breakBlockId ? 1.0f : 0.5f) * speed * 1.4f * 20.0f));
    if (canBreak(world, target.block, tick, actions)) {
        blockBreak(world, target);
        actions.breakActive = false;
        actions.breakDuration = 0;
    }
    (void)dt;
}

void Interaction::buildUseItem(const PlayerActions& actions, const BlockTarget& target, net::InventoryTransaction& out) {
    out.transactionType = 2;
    out.legacyRequestId = 0;
    out.hasLegacy = false;
    out.useItem.actionType = 0;
    out.useItem.triggerType = 0;
    if (target.valid) {
        out.useItem.blockPosition = target.block;
        out.useItem.blockFace = uint8_t(target.face);
    }
    out.useItem.hotBarSlot = int32_t(actions.selectedSlot);
    out.useItem.hand = 0;
    out.useItem.heldItem = actions.hotbar.empty() ? net::ItemStack{} : actions.hotbar[uint32_t(actions.selectedSlot) % actions.hotbar.size()];
    out.useItem.position = actions.physics.position;
    out.useItem.clickedPosition = target.valid ? target.hitPoint : actions.physics.position;
    out.useItem.blockRuntimeId = uint32_t(uint64_t(actions.physics.position.x * 1000) << 20 | uint32_t(actions.physics.position.z));
    out.useItem.clientPrediction = 1;
    out.useItem.clientCooldownState = 0;
}

} // namespace obsidian::game
