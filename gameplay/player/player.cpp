// OBSIDIAN - Player movement controller implementation.
#include "gameplay/player/player.h"
#include "gameplay/physics/collision.h"

#include <algorithm>
#include <cmath>

namespace obsidian::gameplay {

bool Player::head_in_water() const {
    obsidian::math::vec3 eye = eye_position();
    const obsidian::world::BlockDef* d = view_.block_def((int)std::floor(eye.x),
                                                         (int)std::floor(eye.y),
                                                         (int)std::floor(eye.z));
    return d && d->liquid;
}

void Player::apply_movement(const PlayerInput& in, float dt) {
    // Wish direction in world space from yaw.
    float yr = yaw_ * 3.14159265f / 180.0f;
    float fwdX = -std::sin(yr), fwdZ = std::cos(yr);
    float rightX = std::cos(yr), rightZ = std::sin(yr);

    float speed = kWalkSpeed;
    sneaking_ = in.sneak && onGround_ && !flying_;
    sprinting_ = in.sprint && in.moveForward > 0.1f && !sneaking_;
    if (flying_) speed = kFlySpeed;
    else if (inWater_) speed = kSwimSpeed;
    else if (sneaking_) speed = kSneakSpeed;
    else if (sprinting_) speed = kSprintSpeed;

    float wx = fwdX * in.moveForward + rightX * in.moveStrafe;
    float wz = fwdZ * in.moveForward + rightZ * in.moveStrafe;
    float len = std::sqrt(wx * wx + wz * wz);
    if (len > 1.0f) { wx /= len; wz /= len; }

    // Ground movement is direct velocity control (client prediction), air
    // control is partial.
    float control = flying_ || onGround_ || inWater_ ? 1.0f : 0.2f;
    float targetX = wx * speed;
    float targetZ = wz * speed;
    float blend = std::min(1.0f, control * dt * 10.0f);
    vel_.x += (targetX - vel_.x) * blend;
    vel_.z += (targetZ - vel_.z) * blend;

    // Vertical: jump / swim up / fly / gravity.
    if (flying_) {
        float targetY = 0.0f;
        if (in.jump) targetY += speed;
        if (in.sneak) targetY -= speed;
        vel_.y += (targetY - vel_.y) * std::min(1.0f, dt * 10.0f);
    } else if (inWater_) {
        if (in.jump) vel_.y = 3.0f; // swim stroke
        vel_.y -= kGravity * 0.25f * dt; // buoyant sink
        vel_.y = std::max(vel_.y, -3.0f);
    } else if (in.jump && onGround_) {
        vel_.y = kJumpVelocity;
        onGround_ = false;
    } else {
        vel_.y -= kGravity * dt;
        vel_.y = std::max(vel_.y, -kTerminalVelocity);
    }
}

void Player::tick(const PlayerInput& in, float dt) {
    inWater_ = false;
    // Sample the body's middle and feet cells for water contact.
    obsidian::math::vec3 mid{pos_.x, pos_.y + 0.9f, pos_.z};
    const obsidian::world::BlockDef* midDef =
        view_.block_def((int)std::floor(mid.x), (int)std::floor(mid.y), (int)std::floor(mid.z));
    if (midDef && midDef->liquid) inWater_ = true;
    if (inWater_) vel_.y = std::max(vel_.y, -3.0f);

    apply_movement(in, dt);

    // Clamp per-tick movement to avoid tunneling at low tick rates.
    obsidian::math::vec3 delta = vel_ * dt;
    float maxStep = 0.5f * kPlayerWidth; // sub-step when moving fast
    float mag = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
    int steps = std::max(1, (int)std::ceil(mag / maxStep));
    steps = std::min(steps, 8);

    for (int i = 0; i < steps; ++i) {
        MoveResult r = move_aabb(view_, body_aabb(), delta / (float)steps);
        // The moved box min is the body corner; the player position is the
        // feet-center (half width in from the corners).
        pos_.x = r.finalBox.min.x + kPlayerWidth * 0.5f;
        pos_.y = r.finalBox.min.y;
        pos_.z = r.finalBox.min.z + kPlayerWidth * 0.5f;
        if (r.hitX) vel_.x = 0;
        if (r.hitY) vel_.y = 0;
        if (r.hitZ) vel_.z = 0;
        onGround_ = r.onGround;
    }

    if (flying_ && onGround_ && in.sneak) flying_ = false; // land to stop flying
    // Reset jump so holding jump repeatedly hops (handled by input each tick).
}

} // namespace obsidian::gameplay
