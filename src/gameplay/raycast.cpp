#include "raycast.hpp"

#include <cmath>

namespace obsidian {

std::optional<RaycastHit> raycast_blocks(const CollisionWorld& world, const Vec3& origin,
                                         const Vec3& direction, double max_distance,
                                         bool include_liquids) {
    double length = direction.length();
    if (length < 1e-9 || !direction.is_finite()) return std::nullopt;
    Vec3 dir = direction / length;

    int32_t x = static_cast<int32_t>(std::floor(origin.x));
    int32_t y = static_cast<int32_t>(std::floor(origin.y));
    int32_t z = static_cast<int32_t>(std::floor(origin.z));

    auto selectable = [&](int32_t bx, int32_t by, int32_t bz) -> uint32_t {
        uint32_t id = world.block_at(bx, by, bz);
        const BlockDef& def = world.def_at(bx, by, bz);
        if (def.liquid && !include_liquids) return 0;
        if (!def.selectable) return 0;
        if (def.is_cross || def.solid || !def.boxes.empty()) return id;
        return 0;
    };

    if (uint32_t id = selectable(x, y, z)) {
        RaycastHit hit;
        hit.block = {x, y, z};
        hit.point = origin;
        hit.block_id = id;
        return hit;
    }

    int step_x = dir.x > 0 ? 1 : -1;
    int step_y = dir.y > 0 ? 1 : -1;
    int step_z = dir.z > 0 ? 1 : -1;

    auto t_delta = [](double d) { return d == 0.0 ? 1e30 : std::abs(1.0 / d); };
    double td_x = t_delta(dir.x), td_y = t_delta(dir.y), td_z = t_delta(dir.z);
    auto t_max = [](double origin_c, double d, int step) {
        if (d == 0.0) return 1e30;
        double frac = d > 0 ? (std::floor(origin_c) + 1.0 - origin_c)
                            : (origin_c - std::floor(origin_c));
        (void)step;
        return frac * std::abs(1.0 / d);
    };
    double tm_x = t_max(origin.x, dir.x, step_x);
    double tm_y = t_max(origin.y, dir.y, step_y);
    double tm_z = t_max(origin.z, dir.z, step_z);

    IVec3 normal{0, 0, 0};
    double t = 0.0;
    for (int guard = 0; guard < 512; ++guard) {
        if (tm_x < tm_y && tm_x < tm_z) {
            x += step_x;
            t = tm_x;
            tm_x += td_x;
            normal = {-step_x, 0, 0};
        } else if (tm_y < tm_z) {
            y += step_y;
            t = tm_y;
            tm_y += td_y;
            normal = {0, -step_y, 0};
        } else {
            z += step_z;
            t = tm_z;
            tm_z += td_z;
            normal = {0, 0, -step_z};
        }
        if (t > max_distance) return std::nullopt;
        if (uint32_t id = selectable(x, y, z)) {
            RaycastHit hit;
            hit.block = {x, y, z};
            hit.face_normal = normal;
            hit.point = origin + dir * t;
            hit.distance = t;
            hit.block_id = id;
            return hit;
        }
    }
    return std::nullopt;
}

} // namespace obsidian
