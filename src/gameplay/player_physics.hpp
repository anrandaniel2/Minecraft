#pragma once
// Deterministic 20 Hz player movement simulator.
//
// Constants and formulas follow the studied reference behaviour:
//   gravity 0.08/tick^2 with 0.98 vertical retention, jump velocity 0.42,
//   sprint multiplier 1.3, sneak input factor 0.3, ground friction =
//   slipperiness * 0.91 with the cubed ground-speed ratio, air friction
//   0.91 with 0.02 base air speed (0.0259999 sprinting), step height
//   0.5625, jump cooldown 10 ticks, liquid drag 0.8 (0.9 sprinting),
//   liquid jump/sink acceleration +/-0.04, network eye offset 1.62001.
// Motion is integrated axis-by-axis (Y, X, Z) against block AABBs with
// step assistance, and retained state is f32-rounded each tick.
#include <cstdint>

#include "../engine/core/math.hpp"
#include "collision.hpp"

namespace obsidian {

inline constexpr double kGravity = 0.08;
inline constexpr double kGravityDrag = 0.98;
inline constexpr double kJumpVelocity = 0.42;
inline constexpr double kDefaultMovementSpeed = 0.1;
inline constexpr double kDefaultAirSpeed = 0.02;
inline constexpr double kSprintAirSpeed = 0.025999999;
inline constexpr double kSprintSpeedMultiplier = 1.3;
inline constexpr double kSneakInputFactor = 0.3;
inline constexpr double kStepHeight = 0.5625;
inline constexpr uint8_t kJumpDelayTicks = 10;
inline constexpr double kPlayerWidth = 0.6;
inline constexpr double kPlayerHeight = 1.8;
inline constexpr double kPlayerEyeHeight = 1.62;
inline constexpr double kPlayerNetworkOffset = 1.62001;
inline constexpr double kGroundBaseFriction = 0.54600006;

enum class MovementMode : uint8_t { Walking, Flying };

struct MovementInput {
    double strafe = 0.0;  // +left
    double forward = 0.0; // +forward
    double yaw_degrees = 0.0;
    double pitch_degrees = 0.0;
    bool jumping = false;
    bool jump_pressed = false; // edge-triggered jump request this tick
    bool sprinting = false;
    bool sneaking = false;
    bool using_item = false;
    MovementMode mode = MovementMode::Walking;
    bool no_clip = false;
    bool spectator = false;
    double movement_speed = kDefaultMovementSpeed; // attribute before sprint
    double fly_speed = 0.05;
};

struct PlayerState {
    uint64_t tick = 0;
    Vec3 position{}; // feet centre
    Vec3 velocity{};
    Vec3 movement{}; // requested displacement of last tick
    double yaw_degrees = 0.0;
    double pitch_degrees = 0.0;
    bool on_ground = false;
    uint8_t jump_delay = 0;
    float fall_distance = 0.0f;
    bool collided_x = false, collided_y = false, collided_z = false;
    bool in_water = false;
    bool on_climbable = false;
    float swim_amount = 0.0f;

    double height_for(bool sneaking_pose) const { return sneaking_pose ? 1.5 : kPlayerHeight; }
    Aabb aabb(double height) const { return player_aabb(position, kPlayerWidth, height); }
};

struct TickResult {
    uint64_t tick = 0;
    Vec3 position{};
    Vec3 velocity{};
    bool on_ground = false;
    bool jump_initiated = false;
    bool collided_x = false, collided_y = false, collided_z = false;
};

class PlayerSimulator {
public:
    // Advances exactly one tick. `sneaking_pose` requests the lowered
    // pose height this tick (server/pose logic decides the transition).
    TickResult tick(PlayerState& state, const MovementInput& input,
                    const CollisionWorld& world) const;
    static double sneaking_height() { return 1.5; }
};

} // namespace obsidian
