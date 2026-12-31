#include "meshing/culling.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace obsidian {

CameraBasis camera_basis(const Camera& camera) {
    const auto cos_pitch = std::cos(camera.pitch);
    const Vec3 forward{std::sin(camera.yaw) * cos_pitch, std::sin(camera.pitch),
                       -std::cos(camera.yaw) * cos_pitch};
    const Vec3 right{std::cos(camera.yaw), 0.0f, std::sin(camera.yaw)};
    const Vec3 up = normalize(cross(right, forward));
    return {normalize(forward), normalize(right), up};
}

Vec3 world_to_camera(const Camera& camera, const Vec3& point) {
    const auto basis = camera_basis(camera);
    const auto relative = point - camera.position;
    return {dot(relative, basis.right), dot(relative, basis.up), dot(relative, basis.forward)};
}

bool point_in_frustum(const Camera& camera, const Vec3& point, float near_plane, float far_plane) {
    const auto p = world_to_camera(camera, point);
    if (p.z < near_plane || p.z > far_plane) return false;
    const auto aspect = static_cast<float>(camera.width) / std::max(1, camera.height);
    const auto tangent = std::tan(radians(camera.field_of_view) * 0.5f);
    const auto vertical = p.z * tangent;
    const auto horizontal = vertical * aspect;
    return std::abs(p.x) <= horizontal && std::abs(p.y) <= vertical;
}

bool aabb_in_frustum(const Camera& camera, const Aabb& bounds, float near_plane, float far_plane) {
    std::array<Vec3, 8> corners{};
    std::size_t index = 0;
    for (int x = 0; x < 2; ++x) for (int y = 0; y < 2; ++y) for (int z = 0; z < 2; ++z) {
        corners[index++] = {x ? bounds.maximum.x : bounds.minimum.x,
                            y ? bounds.maximum.y : bounds.minimum.y,
                            z ? bounds.maximum.z : bounds.minimum.z};
    }
    const auto aspect = static_cast<float>(camera.width) / std::max(1, camera.height);
    const auto tangent = std::tan(radians(camera.field_of_view) * 0.5f);
    bool all_left = true, all_right = true, all_bottom = true, all_top = true;
    bool all_near = true, all_far = true;
    for (const auto& corner : corners) {
        const auto p = world_to_camera(camera, corner);
        const auto vertical = std::max(p.z, 0.0001f) * tangent;
        const auto horizontal = vertical * aspect;
        all_left = all_left && p.x < -horizontal;
        all_right = all_right && p.x > horizontal;
        all_bottom = all_bottom && p.y < -vertical;
        all_top = all_top && p.y > vertical;
        all_near = all_near && p.z < near_plane;
        all_far = all_far && p.z > far_plane;
    }
    return !(all_left || all_right || all_bottom || all_top || all_near || all_far);
}

} // namespace obsidian
