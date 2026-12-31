#pragma once
#include "core/Math.h"
#include "world/World.h"

namespace obsidian::game {

struct PlayerPhysicsState {
    Vec3 position{0, 70, 0};
    Vec3 velocity{0, 0, 0};
    float yaw = 0, pitch = 0;
    bool onGround = false;
    bool inWater = false;
    bool sprinting = false;
    bool sneaking = false;
    bool flying = false;
    bool jumping = false;
    Vec2 moveInput{0, 0}; // +x strafe, +y forward
};

struct CollisionResult {
    bool horizontalCollision = false;
    bool verticalCollision = false;
    bool onGround = false;
};

class Physics {
public:
    static constexpr float kPlayerWidth = 0.6f;
    static constexpr float kPlayerHeight = 1.8f;
    static constexpr float kEyeHeight = 1.62f;
    static constexpr float kSneakEyeHeight = 1.27f;
    static constexpr float kGravity = 28.0f;
    static constexpr float kJumpVelocity = 8.4f;

    static AABB playerBox(const Vec3& pos, bool sneaking = false);
    static CollisionResult step(PlayerPhysicsState& state, const world::World& world, float dt);
    static bool isSolidAt(const world::World& world, int32_t x, int32_t y, int32_t z);
};

} // namespace obsidian::game
