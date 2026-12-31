#pragma once

#include "engine/math.h"
#include "physics/collision.h"
#include "world/world.h"

namespace obsidian {

enum class GameMode { Survival, Creative, Adventure, Spectator };

struct MovementInput {
    float forward = 0.0f;
    float right = 0.0f;
    bool jump = false;
    bool sprint = false;
    bool sneak = false;
    bool fly_up = false;
    bool fly_down = false;
};

class Player {
public:
    Player();

    void update(float delta_seconds, const MovementInput& input, const World& world);
    void look(float dx, float dy, float sensitivity, bool invert_y = false);
    void toggle_flight();
    void respawn(const Vec3& position = {0.5f, 70.0f, 0.5f});
    void damage(float amount);
    void heal(float amount);

    const Vec3& position() const { return position_; }
    const Vec3& velocity() const { return velocity_; }
    Vec3 eye_position() const { return {position_.x, position_.y + 1.62f, position_.z}; }
    float yaw() const { return yaw_; }
    float pitch() const { return pitch_; }
    float health() const { return health_; }
    bool on_ground() const { return on_ground_; }
    bool in_water() const { return in_water_; }
    bool flying() const { return flying_; }
    GameMode game_mode() const { return game_mode_; }
    void set_game_mode(GameMode mode) { game_mode_ = mode; if (mode != GameMode::Creative) flying_ = false; }
    PlayerBounds bounds() const { return player_bounds(position_); }

private:
    Vec3 position_{0.5f, 70.0f, 0.5f};
    Vec3 velocity_;
    float yaw_ = 0.0f;
    float pitch_ = 0.0f;
    float health_ = 20.0f;
    bool on_ground_ = false;
    bool in_water_ = false;
    bool flying_ = false;
    GameMode game_mode_ = GameMode::Survival;
};

} // namespace obsidian
