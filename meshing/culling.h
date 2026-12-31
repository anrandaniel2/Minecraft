#pragma once

#include "renderer/renderer_types.h"

namespace obsidian {

struct CameraBasis {
    Vec3 forward;
    Vec3 right;
    Vec3 up;
};

CameraBasis camera_basis(const Camera& camera);
Vec3 world_to_camera(const Camera& camera, const Vec3& point);
bool point_in_frustum(const Camera& camera, const Vec3& point, float near_plane = 0.1f,
                      float far_plane = 256.0f);
bool aabb_in_frustum(const Camera& camera, const Aabb& bounds, float near_plane = 0.1f,
                     float far_plane = 256.0f);

} // namespace obsidian
