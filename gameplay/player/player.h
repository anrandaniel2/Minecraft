// =============================================================================
// OBSIDIAN - Player state, camera & movement controller
// -----------------------------------------------------------------------------
// Client-side predicted player: AABB body, walk/sprint/sneak/jump/fly/swim
// speeds, gravity & terminal velocity, and the first/third-person camera state.
// The simulation is driven by fixed-timestep ticks; interpolation happens at
// render time from the two most recent tick states.
// =============================================================================
#pragma once

#include "world/streaming/world_view.h"
#include "engine/core/math/vec.h"
#include "engine/core/math/aabb.h"

namespace obsidian::gameplay {

// Player body dimensions (Bedrock: 0.6 x 1.8, eye at 1.62).
constexpr float kPlayerWidth = 0.6f;
constexpr float kPlayerHeight = 1.8f;
constexpr float kEyeHeight = 1.62f;
constexpr float kSneakEyeHeight = 1.27f;

// Horizontal speeds (blocks/second), matched to vanilla values.
constexpr float kWalkSpeed = 4.317f;
constexpr float kSprintSpeed = 5.612f;
constexpr float kSneakSpeed = 1.295f;
constexpr float kFlySpeed = 10.9f;
constexpr float kSwimSpeed = 2.0f;

// Gravity/terminal velocity (blocks/s^2, blocks/s).
constexpr float kGravity = 32.0f;
constexpr float kTerminalVelocity = 78.4f;
constexpr float kJumpVelocity = 8.4f; // ~1.25 block jump apex

struct PlayerInput {
    float moveForward = 0.0f;  // -1..1 (W/S)
    float moveStrafe = 0.0f;   // -1..1 (A/D)
    bool jump = false;
    bool sneak = false;
    bool sprint = false;
};

class Player {
public:
    explicit Player(const obsidian::world::IWorldView& view) : view_(view) {}

    // --- State ---------------------------------------------------------------
    obsidian::math::vec3 position() const { return pos_; } // feet-center
    obsidian::math::vec3 velocity() const { return vel_; }
    float yaw() const { return yaw_; }
    float pitch() const { return pitch_; }
    bool on_ground() const { return onGround_; }
    bool flying() const { return flying_; }
    bool in_water() const { return inWater_; }
    bool sneaking() const { return sneaking_; }
    bool sprinting() const { return sprinting_; }

    void set_position(const obsidian::math::vec3& p) { pos_ = p; }
    void set_velocity(const obsidian::math::vec3& v) { vel_ = v; }
    void set_rotation(float yawDeg, float pitchDeg) { yaw_ = yawDeg; pitch_ = pitchDeg; }
    void set_flying(bool f) { flying_ = f; }

    // Server correction (position sync): snap and keep velocity.
    void correct_from_server(const obsidian::math::vec3& p) {
        pos_ = p;
    }

    // Body AABB at the current position.
    obsidian::math::AABB body_aabb() const {
        float half = kPlayerWidth * 0.5f;
        return {{pos_.x - half, pos_.y, pos_.z - half},
                {pos_.x + half, pos_.y + (sneaking_ ? kPlayerHeight - 0.25f : kPlayerHeight),
                 pos_.z + half}};
    }

    // Camera (eye) position with smooth sneak offset.
    obsidian::math::vec3 eye_position() const {
        float h = sneaking_ ? kSneakEyeHeight : kEyeHeight;
        return {pos_.x, pos_.y + h, pos_.z};
    }

    obsidian::math::vec3 look_direction() const {
        float yr = yaw_ * 3.14159265f / 180.0f;
        float pr = pitch_ * 3.14159265f / 180.0f;
        float cosP = std::cos(pr);
        return {-std::sin(yr) * cosP, -std::sin(pr), std::cos(yr) * cosP};
    }

    // Fixed-timestep tick: apply input + physics. dt in seconds.
    void tick(const PlayerInput& in, float dt);

private:
    void apply_movement(const PlayerInput& in, float dt);
    bool head_in_water() const;

    const obsidian::world::IWorldView& view_;
    obsidian::math::vec3 pos_{0, 80, 0};
    obsidian::math::vec3 vel_{0, 0, 0};
    float yaw_ = 0.0f, pitch_ = 0.0f;
    bool onGround_ = false;
    bool flying_ = false;
    bool inWater_ = false;
    bool sneaking_ = false;
    bool sprinting_ = false;
};

} // namespace obsidian::gameplay
