#include "game/Physics.h"
#include <algorithm>
#include <cmath>

namespace obsidian::game {

AABB Physics::playerBox(const Vec3& pos, bool sneaking) {
    float half = kPlayerWidth * 0.5f;
    return {{pos.x - half, pos.y, pos.z - half},
            {pos.x + half, pos.y + (sneaking ? 1.5f : kPlayerHeight), pos.z + half}};
}

bool Physics::isSolidAt(const world::World& world, int32_t x, int32_t y, int32_t z) {
    uint32_t rt = world.blockAt(x, y, z);
    const world::BlockInfo& info = world.registry().info(rt);
    return info.solid && info.shape != world::BlockShape::Air;
}

CollisionResult Physics::step(PlayerPhysicsState& s, const world::World& world, float dt) {
    CollisionResult res{};
    dt = std::clamp(dt, 0.0f, 0.05f);
    float speed = s.sprinting ? 5.612f : s.sneaking ? 1.3f : 4.317f;
    if (s.flying) speed *= 2.0f;

    // Desired horizontal velocity from input relative to yaw.
    float sinY = std::sin(s.yaw), cosY = std::cos(s.yaw);
    float fwdX = sinY, fwdZ = -cosY;
    float rightX = cosY, rightZ = sinY;
    float targetX = (rightX * s.moveInput.x + fwdX * s.moveInput.y) * speed;
    float targetZ = (rightZ * s.moveInput.x + fwdZ * s.moveInput.y) * speed;
    float accel = s.onGround ? 12.0f : 3.0f;
    float t = std::min(1.0f, accel * dt);
    s.velocity.x += (targetX - s.velocity.x) * t;
    s.velocity.z += (targetZ - s.velocity.z) * t;

    // Water check at feet and torso.
    uint32_t feet = world.blockAt(int(std::floor(s.position.x)), int(std::floor(s.position.y + 0.2f)),
                                  int(std::floor(s.position.z)));
    uint32_t torso = world.blockAt(int(std::floor(s.position.x)), int(std::floor(s.position.y + 1.0f)),
                                   int(std::floor(s.position.z)));
    s.inWater = world.registry().info(feet).shape == world::BlockShape::Liquid ||
                world.registry().info(torso).shape == world::BlockShape::Liquid;

    if (s.flying) {
        float vy = 0;
        if (s.jumping) vy += 6.0f;
        if (s.sneaking) vy -= 6.0f;
        s.velocity.y += (vy - s.velocity.y) * std::min(1.0f, 10.0f * dt);
    } else if (s.inWater) {
        s.velocity.y -= kGravity * 0.12f * dt;
        if (s.jumping) s.velocity.y = std::min(s.velocity.y + 22.0f * dt, 3.5f);
        s.velocity.y = std::max(-2.5f, s.velocity.y);
    } else {
        s.velocity.y -= kGravity * dt;
        if (s.jumping && s.onGround) {
            s.velocity.y = kJumpVelocity;
            s.onGround = false;
        }
    }

    // Axis-separated swept AABB collision with step-up (0.6 blocks).
    auto collides = [&](const Vec3& p) {
        AABB box = playerBox(p, s.sneaking);
        int x0 = int(std::floor(box.min.x)), x1 = int(std::floor(box.max.x - 1e-4f));
        int y0 = int(std::floor(box.min.y)), y1 = int(std::floor(box.max.y - 1e-4f));
        int z0 = int(std::floor(box.min.z)), z1 = int(std::floor(box.max.z - 1e-4f));
        for (int y = y0; y <= y1; ++y)
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x)
                    if (isSolidAt(world, x, y, z)) return true;
        return false;
    };

    auto moveAxis = [&](int axis, float delta) {
        if (std::abs(delta) < 1e-6f) return;
        Vec3 np = s.position;
        if (axis == 0) np.x += delta;
        else if (axis == 1) np.y += delta;
        else np.z += delta;
        if (!collides(np)) { s.position = np; return; }
        // Step-up for horizontal movement on ground.
        if (axis != 1 && s.onGround && !s.sneaking) {
            Vec3 step = np; step.y += 0.6f;
            if (!collides(step)) { s.position = step; return; }
        }
        if (axis == 0) res.horizontalCollision = true;
        if (axis == 2) res.horizontalCollision = true;
        if (axis == 1) {
            res.verticalCollision = true;
            if (delta < 0) res.onGround = true;
            s.velocity.y = 0;
        }
    };

    moveAxis(0, s.velocity.x * dt);
    moveAxis(2, s.velocity.z * dt);
    moveAxis(1, s.velocity.y * dt);

    // Ground probe.
    if (!res.onGround && !s.flying) {
        Vec3 probe = s.position; probe.y -= 0.06f;
        res.onGround = collides(probe) && s.velocity.y <= 0;
    }
    s.onGround = res.onGround;
    if (s.position.y < -100.0f) { s.position.y = 120.0f; s.velocity = {}; }
    return res;
}

} // namespace obsidian::game
