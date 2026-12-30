#pragma once
// First/third-person camera. Eye height follows pose (standing 1.62,
// sneaking 1.27, swimming 0.4); third-person distance is clamped by a
// raycast against solid blocks so the camera never enters terrain.
#include <cstdint>

#include "../engine/core/math.hpp"
#include "collision.hpp"
#include "player_physics.hpp"
#include "raycast.hpp"

namespace obsidian {

enum class CameraMode : uint8_t { FirstPerson, ThirdPersonBack, ThirdPersonFront };

struct Camera {
    CameraMode mode = CameraMode::FirstPerson;
    float fov_degrees = 75.0f;
    float third_person_distance = 4.0f;

    double eye_height(bool sneaking, bool swimming) const {
        if (swimming) return 0.4;
        if (sneaking) return 1.27;
        return kPlayerEyeHeight;
    }

    // Eye/world camera position for a player state.
    Vec3 eye_position(const PlayerState& player, const CollisionWorld* world) const {
        Vec3 eye = player.position + Vec3{0, eye_height(false, false), 0};
        if (mode == CameraMode::FirstPerson) return eye;
        Vec3 look = view_direction(static_cast<float>(player.pitch_degrees),
                                   static_cast<float>(player.yaw_degrees));
        double dir_sign = mode == CameraMode::ThirdPersonBack ? -1.0 : 1.0;
        Vec3 wanted = eye + look * (dir_sign * third_person_distance);
        if (!world) return wanted;
        // Clamp by marching the segment eye->wanted.
        auto hit = raycast_blocks(*world, eye, look * dir_sign, third_person_distance);
        if (hit) {
            double dist = std::max(0.25, hit->distance - 0.25);
            return eye + look * (dir_sign * dist);
        }
        return wanted;
    }

    Mat4 view_matrix(const PlayerState& player, const CollisionWorld* world) const {
        Vec3 eye = eye_position(player, world);
        Vec3 look = view_direction(static_cast<float>(player.pitch_degrees),
                                   static_cast<float>(player.yaw_degrees));
        Vec3 target = eye + look;
        if (mode == CameraMode::ThirdPersonFront) {
            // Front camera looks back at the player model.
            target = player.position + Vec3{0, kPlayerEyeHeight, 0};
            Vec3 up{0, 1, 0};
            return Mat4::look_at(eye, target, up);
        }
        Vec3 up{0, 1, 0};
        // Looking straight up/down degenerates the up hint; nudge target.
        if (std::abs(look.y) > 0.999) up = {0, 0, look.y > 0 ? -1.0 : 1.0};
        return Mat4::look_at(eye, target, up);
    }

    Mat4 projection_matrix(float aspect) const {
        float fov_rad = fov_degrees * 3.14159265358979323846f / 180.0f;
        return Mat4::perspective_radians(fov_rad, aspect, 0.05f, 1000.0f);
    }
};

} // namespace obsidian
