#include "gameplay/player.h"

#include <algorithm>
#include <cmath>

namespace obsidian {

Player::Player() = default;

void Player::look(float dx, float dy, float sensitivity, bool invert_y) {
    yaw_ += dx * 0.0025f * sensitivity;
    pitch_ += dy * 0.0025f * sensitivity * (invert_y ? -1.0f : 1.0f);
    pitch_ = clamp(pitch_, radians(-89.0f), radians(89.0f));
    if (yaw_ > kPi) yaw_ -= 2.0f * kPi;
    if (yaw_ < -kPi) yaw_ += 2.0f * kPi;
}

void Player::toggle_flight() {
    if (game_mode_ == GameMode::Creative || game_mode_ == GameMode::Spectator) flying_ = !flying_;
}

void Player::respawn(const Vec3& position) {
    position_ = position;
    velocity_ = {};
    health_ = 20.0f;
    flying_ = false;
    on_ground_ = false;
}

void Player::damage(float amount) {
    if (game_mode_ == GameMode::Creative || game_mode_ == GameMode::Spectator) return;
    health_ = std::max(0.0f, health_ - std::max(0.0f, amount));
}

void Player::heal(float amount) { health_ = std::min(20.0f, health_ + std::max(0.0f, amount)); }

void Player::update(float delta_seconds, const MovementInput& input, const World& world) {
    delta_seconds = clamp(delta_seconds, 0.0f, 0.05f);
    if (delta_seconds == 0.0f) return;
    const auto feet_block = world.get_block(static_cast<int>(std::floor(position_.x)),
                                            static_cast<int>(std::floor(position_.y + 0.1f)),
                                            static_cast<int>(std::floor(position_.z)));
    in_water_ = is_liquid(feet_block);
    if (game_mode_ == GameMode::Spectator) {
        flying_ = true;
    }

    const float sin_yaw = std::sin(yaw_);
    const float cos_yaw = std::cos(yaw_);
    const Vec3 forward{sin_yaw, 0.0f, -cos_yaw};
    const Vec3 right{cos_yaw, 0.0f, sin_yaw};
    auto wish = forward * input.forward + right * input.right;
    if (length(wish) > 1.0f) wish = normalize(wish);

    float speed = input.sprint ? 5.6f : 4.3f;
    if (input.sneak) speed *= 0.3f;
    if (in_water_ && !flying_) speed = 3.0f;
    if (flying_) speed = input.sprint ? 16.0f : 10.0f;
    if (game_mode_ == GameMode::Spectator) speed = 12.0f;
    const auto target_x = wish.x * speed;
    const auto target_z = wish.z * speed;
    const auto acceleration = on_ground_ || flying_ || in_water_ ? 12.0f : 3.0f;
    velocity_.x = lerp(velocity_.x, target_x, clamp(acceleration * delta_seconds, 0.0f, 1.0f));
    velocity_.z = lerp(velocity_.z, target_z, clamp(acceleration * delta_seconds, 0.0f, 1.0f));

    if (flying_) {
        velocity_.y = lerp(velocity_.y, (input.fly_up ? 8.0f : 0.0f) - (input.fly_down ? 8.0f : 0.0f),
                           clamp(10.0f * delta_seconds, 0.0f, 1.0f));
        on_ground_ = false;
    } else if (in_water_) {
        velocity_.y -= 5.0f * delta_seconds;
        if (input.jump || input.fly_up) velocity_.y = 3.2f;
        velocity_.y = std::max(velocity_.y, -3.0f);
        velocity_.y *= std::max(0.0f, 1.0f - 2.0f * delta_seconds);
    } else {
        velocity_.y -= 28.0f * delta_seconds;
        if (input.jump && on_ground_) {
            velocity_.y = 8.8f;
            on_ground_ = false;
        }
        velocity_.y = std::max(velocity_.y, -55.0f);
    }

    const auto old_y = position_.y;
    move_axis(world, position_, 0, velocity_.x * delta_seconds);
    move_axis(world, position_, 2, velocity_.z * delta_seconds);
    const auto accepted_y = move_axis(world, position_, 1, velocity_.y * delta_seconds);
    if (accepted_y == 0.0f && velocity_.y != 0.0f) {
        if (velocity_.y < 0.0f) on_ground_ = true;
        velocity_.y = 0.0f;
    } else {
        on_ground_ = false;
    }
    if (!flying_ && position_.y < old_y - 0.001f && velocity_.y < 0.0f && accepted_y == 0.0f) on_ground_ = true;
    if (position_.y < -64.0f) {
        damage(4.0f);
        respawn({0.5f, 70.0f, 0.5f});
    }
}

} // namespace obsidian
