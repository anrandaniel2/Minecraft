#include "player_physics.hpp"

#include <algorithm>
#include <cmath>

namespace obsidian {
namespace {

double clamp_axis(double v) { return std::max(-1.0, std::min(1.0, v)); }

bool point_in_liquid(const CollisionWorld& world, const Vec3& p) {
    int32_t bx = static_cast<int32_t>(std::floor(p.x));
    int32_t by = static_cast<int32_t>(std::floor(p.y));
    int32_t bz = static_cast<int32_t>(std::floor(p.z));
    return world.def_at(bx, by, bz).liquid;
}

// Moves the player box along one axis, clamping against colliders.
// Returns the applied displacement on that axis.
double move_axis(const CollisionWorld& world, const Aabb& box, int axis, double delta,
                 bool& collided) {
    if (delta == 0.0) return 0.0;
    Aabb swept = box.swept(Vec3{axis == 0 ? delta : 0.0, axis == 1 ? delta : 0.0,
                                axis == 2 ? delta : 0.0});
    std::vector<Aabb> colliders = world.colliders_in(swept);
    double allowed = delta;
    for (const Aabb& c : colliders) {
        if (!c.intersects(box.translated(Vec3{axis == 0 ? delta : 0.0, axis == 1 ? delta : 0.0,
                                                     axis == 2 ? delta : 0.0})))
            continue;
        if (axis == 1) {
            if (delta < 0) allowed = std::max(allowed, c.max.y - box.min.y);
            else allowed = std::min(allowed, c.min.y - box.max.y);
        } else if (axis == 0) {
            if (delta < 0) allowed = std::max(allowed, c.max.x - box.min.x);
            else allowed = std::min(allowed, c.min.x - box.max.x);
        } else {
            if (delta < 0) allowed = std::max(allowed, c.max.z - box.min.z);
            else allowed = std::min(allowed, c.min.z - box.max.z);
        }
    }
    if (allowed != delta) collided = true;
    // Never move backwards through a collider when already touching it.
    if (delta > 0 && allowed < 0) allowed = 0;
    if (delta < 0 && allowed > 0) allowed = 0;
    return allowed;
}

Aabb box_at(const Vec3& feet, double height) {
    return player_aabb(feet, kPlayerWidth, height);
}

bool overlaps_any(const CollisionWorld& world, const Aabb& box) {
    return !world.colliders_in(box).empty();
}

} // namespace

TickResult PlayerSimulator::tick(PlayerState& state, const MovementInput& input_in,
                                 const CollisionWorld& world) const {
    MovementInput input = input_in;
    state.position = state.position.rounded();
    state.velocity = state.velocity.rounded();
    ++state.tick;

    double height = state.height_for(input.sneaking && input.mode != MovementMode::Flying);

    // Input processing: clamp, pose/item slowdown (reference process()).
    double pose_factor = (input.sneaking && input.mode != MovementMode::Flying)
                             ? kSneakInputFactor
                             : 1.0;
    double item_factor = input.using_item ? 0.1225 : 1.0;
    double strafe = clamp_axis(input.strafe) * 0.98 * pose_factor * item_factor;
    double forward = clamp_axis(input.forward) * 0.98 * pose_factor * item_factor;

    // Environment sampling at current position.
    Vec3 feet = state.position;
    bool in_water = point_in_liquid(world, feet + Vec3{0, 0.4, 0}) ||
                    point_in_liquid(world, feet + Vec3{0, kPlayerEyeHeight, 0});
    state.in_water = in_water;
    int32_t below_y = static_cast<int32_t>(std::floor(feet.y - 0.5));
    const BlockDef& below_def = world.def_at(static_cast<int32_t>(std::floor(feet.x)), below_y,
                                             static_cast<int32_t>(std::floor(feet.z)));
    double slipperiness = below_def.friction;
    bool on_climbable = world.def_at(static_cast<int32_t>(std::floor(feet.x)),
                                     static_cast<int32_t>(std::floor(feet.y)),
                                     static_cast<int32_t>(std::floor(feet.z)))
                            .climbable ||
                        world.def_at(static_cast<int32_t>(std::floor(feet.x)),
                                     static_cast<int32_t>(std::floor(feet.y + 0.9)),
                                     static_cast<int32_t>(std::floor(feet.z)))
                            .climbable;
    (void)on_climbable;
    state.on_climbable = world.def_at(static_cast<int32_t>(std::floor(feet.x)),
                                      static_cast<int32_t>(std::floor(feet.y)),
                                      static_cast<int32_t>(std::floor(feet.z)))
                             .climbable;
    bool climbing = state.on_climbable;

    bool flying = input.mode == MovementMode::Flying;
    bool spectator = input.spectator || input.no_clip;

    // Horizontal acceleration (relative movement model).
    Vec3 velocity = state.velocity;
    double effective_speed = input.movement_speed * (input.sprinting ? kSprintSpeedMultiplier : 1.0);
    auto apply_relative = [&](double speed) {
        double force_squared = forward * forward + strafe * strafe;
        if (force_squared < 1e-4) return;
        double force = speed / std::sqrt(std::max(force_squared, 1.0));
        double s = strafe * force;
        double f = forward * force;
        double yaw_rad = input.yaw_degrees * 3.14159265358979323846 / 180.0;
        double sin_yaw = std::sin(yaw_rad);
        double cos_yaw = std::cos(yaw_rad);
        velocity.x += s * cos_yaw - f * sin_yaw;
        velocity.z += s * sin_yaw + f * cos_yaw;
    };

    if (!spectator) {
        if (flying) {
            double speed = input.fly_speed * (input.sprinting ? 2.0 : 1.0);
            // Sneak descends in flight instead of slowing horizontal travel.
            double saved_strafe = strafe, saved_forward = forward;
            if (input.sneaking) { /* pose factor already applied via input copy below */ }
            (void)saved_strafe; (void)saved_forward;
            apply_relative(speed);
        } else if (in_water) {
            apply_relative(0.02 * (input.sprinting ? 1.3 : 1.0) *
                           (state.on_ground ? (effective_speed / kDefaultMovementSpeed) : 1.0));
        } else if (state.on_ground) {
            double drag = slipperiness * 0.91;
            double ratio = drag == 0.0 ? 1.0 : kGroundBaseFriction / drag;
            apply_relative(effective_speed * ratio * ratio * ratio);
        } else {
            double air_speed = input.sprinting ? kSprintAirSpeed : kDefaultAirSpeed;
            if (input.sprinting && (forward > 0.01 || strafe != 0.0)) {
                // Sprinting keeps ground ratio in air via the sprint air speed.
            }
            apply_relative(air_speed * (input.sprinting ? kSprintSpeedMultiplier : 1.0) *
                           (effective_speed / (kDefaultMovementSpeed *
                                               (input.sprinting ? kSprintSpeedMultiplier : 1.0))));
            // Simpler equivalent used above reduces to air_speed when speed is default.
            (void)air_speed;
        }
    }

    // Jump handling (grounded, not in liquid, cooldown elapsed).
    bool jump_initiated = false;
    if (!flying && !in_water && !climbing && input.jump_pressed && state.on_ground &&
        state.jump_delay == 0 && !spectator) {
        velocity.y = kJumpVelocity;
        if (input.sprinting) {
            double yaw_rad = input.yaw_degrees * 3.14159265358979323846 / 180.0;
            velocity.x += -std::sin(yaw_rad) * 0.2;
            velocity.z += std::cos(yaw_rad) * 0.2;
        }
        state.jump_delay = kJumpDelayTicks;
        jump_initiated = true;
    }

    // Vertical forces.
    if (flying) {
        velocity.y *= 0.91;
        if (input.jumping) velocity.y += input.fly_speed * 2.0;
        if (input.sneaking) velocity.y -= input.fly_speed * 2.0;
    } else if (spectator) {
        if (input.jumping) velocity.y += 0.1;
        if (input.sneaking) velocity.y -= 0.1;
        velocity.y *= 0.9;
    } else if (in_water) {
        if (input.jumping) velocity.y += 0.04;
        if (input.sneaking) velocity.y -= 0.04;
        // Gentle sink when idle at the surface keeps swimmers afloat-neutral.
        if (!input.jumping && !input.sneaking && velocity.y < -0.02) velocity.y = -0.02;
        velocity.y *= 0.8;
        velocity.x *= input.sprinting ? 0.9 : 0.8;
        velocity.z *= input.sprinting ? 0.9 : 0.8;
    } else if (climbing) {
        velocity.y *= 0.8;
        if (input.jumping) velocity.y = 0.2;
        else if (input.sneaking) velocity.y = -0.15;
        else if (velocity.y < -0.15) velocity.y = -0.15;
    } else if (!jump_initiated) {
        // Gravity applies from the tick after a jump impulse, so the full
        // 0.42 first step is travelled (jump rise ~= 1.25 blocks).
        velocity.y -= kGravity;
        velocity.y *= kGravityDrag;
    }

    if (state.jump_delay > 0 && !jump_initiated) --state.jump_delay;

    state.movement = velocity;
    state.position = state.position.rounded();
    velocity = velocity.rounded();

    bool collided_x = false, collided_y = false, collided_z = false;
    state.collided_x = state.collided_y = state.collided_z = false;

    if (!spectator) {
        // Sneak edge guard: when sneaking on ground, cancel horizontal
        // motion that would leave the supporting column.
        if (input.sneaking && state.on_ground && !flying) {
            Vec3 probe = state.position + Vec3{velocity.x, -0.5625, velocity.z};
            bool supported = false;
            for (double ox : {-0.3, 0.3})
                for (double oz : {-0.3, 0.3}) {
                    Vec3 p{probe.x + ox, state.position.y, probe.z + oz};
                    int32_t bx = static_cast<int32_t>(std::floor(p.x));
                    int32_t bz = static_cast<int32_t>(std::floor(p.z));
                    int32_t by = static_cast<int32_t>(std::floor(state.position.y - 0.5));
                    if (world.def_at(bx, by, bz).solid) supported = true;
                }
            if (!supported) {
                velocity.x = state.position.x == probe.x ? velocity.x : 0.0;
                velocity.z = state.position.z == probe.z ? velocity.z : 0.0;
                // Conservative: only zero the axis that exits support.
                if (!supported) { velocity.x = 0.0; velocity.z = 0.0; }
            }
        }

        Aabb box = box_at(state.position, height);
        double pre_y = velocity.y;
        double dy = move_axis(world, box, 1, velocity.y, collided_y);
        state.position.y += dy;
        if (collided_y) {
            velocity.y = 0.0;
            if (pre_y < 0) state.on_ground = true;
        } else {
            state.on_ground = false;
        }

        auto move_horizontal = [&](int axis, double delta, bool& collided) -> double {
            Aabb current = box_at(state.position, height);
            double applied = move_axis(world, current, axis, delta, collided);
            if (collided && state.on_ground && !flying) {
                // Step assistance: try lifting by the step height.
                double step = kStepHeight;
                Aabb lifted = current.translated({0, step, 0});
                if (!overlaps_any(world, lifted)) {
                    Vec3 shift{axis == 0 ? delta : 0.0, step, axis == 2 ? delta : 0.0};
                    Aabb stepped_box = current.translated(shift);
                    bool dummy = false;
                    double stepped = move_axis(world, lifted, axis, delta, dummy);
                    (void)stepped_box;
                    if (!dummy || std::abs(stepped) >= std::abs(delta) - 1e-9) {
                        state.position.y += step;
                        applied = stepped;
                        collided = false;
                        // Settle back down onto the step surface.
                        Aabb lowered_box = box_at(state.position, height);
                        bool down_hit = false;
                        double down = move_axis(world, lowered_box, 1, -step - 0.01, down_hit);
                        state.position.y += down;
                        state.on_ground = true;
                    }
                }
            }
            return applied;
        };

        double dx = move_horizontal(0, velocity.x, collided_x);
        state.position.x += dx;
        if (collided_x) velocity.x = 0.0;
        double dz = move_horizontal(2, velocity.z, collided_z);
        state.position.z += dz;
        if (collided_z) velocity.z = 0.0;
    } else {
        state.position += velocity;
        state.on_ground = false;
    }

    // Ground retention / air retention of horizontal velocity happens at
    // the start of the next tick's acceleration in vanilla travel; apply
    // drag to retained velocity now for the stored state, except that
    // ground friction uses the surface under the feet after the move.
    if (!spectator && !flying && !in_water) {
        if (state.on_ground) {
            double retention = below_def.friction * 0.91;
            velocity.x *= retention;
            velocity.z *= retention;
        } else {
            velocity.x *= 0.91;
            velocity.z *= 0.91;
        }
    }

    if (state.on_ground) state.fall_distance = 0.0f;
    else if (velocity.y < 0) state.fall_distance += static_cast<float>(-velocity.y);

    state.velocity = velocity.rounded();
    state.position = state.position.rounded();
    state.yaw_degrees = input.yaw_degrees;
    state.pitch_degrees = input.pitch_degrees;
    state.collided_x = collided_x;
    state.collided_y = collided_y;
    state.collided_z = collided_z;
    if (jump_initiated) state.on_ground = false;

    TickResult result;
    result.tick = state.tick;
    result.position = state.position;
    result.velocity = state.velocity;
    result.on_ground = state.on_ground;
    result.jump_initiated = jump_initiated;
    result.collided_x = collided_x;
    result.collided_y = collided_y;
    result.collided_z = collided_z;
    return result;
}

} // namespace obsidian
