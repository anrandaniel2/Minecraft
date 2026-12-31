#include "physics/collision.h"

#include <algorithm>
#include <cmath>

namespace obsidian {

PlayerBounds player_bounds(const Vec3& feet) {
    constexpr float half_width = 0.3f;
    constexpr float height = 1.8f;
    return {{feet.x - half_width, feet.y, feet.z - half_width},
            {feet.x + half_width, feet.y + height, feet.z + half_width}};
}

bool overlaps(const PlayerBounds& a, const PlayerBounds& b) {
    return a.minimum.x < b.maximum.x && a.maximum.x > b.minimum.x &&
           a.minimum.y < b.maximum.y && a.maximum.y > b.minimum.y &&
           a.minimum.z < b.maximum.z && a.maximum.z > b.minimum.z;
}

bool world_collides(const World& world, const PlayerBounds& bounds) {
    const auto min_x = static_cast<int>(std::floor(bounds.minimum.x));
    const auto max_x = static_cast<int>(std::floor(bounds.maximum.x));
    const auto min_y = static_cast<int>(std::floor(bounds.minimum.y));
    const auto max_y = static_cast<int>(std::floor(bounds.maximum.y));
    const auto min_z = static_cast<int>(std::floor(bounds.minimum.z));
    const auto max_z = static_cast<int>(std::floor(bounds.maximum.z));
    for (int x = min_x; x <= max_x; ++x) {
        for (int y = min_y; y <= max_y; ++y) {
            for (int z = min_z; z <= max_z; ++z) {
                if (!is_solid(world.get_block(x, y, z))) continue;
                const PlayerBounds block{{static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)},
                                         {static_cast<float>(x + 1), static_cast<float>(y + 1), static_cast<float>(z + 1)}};
                if (overlaps(bounds, block)) return true;
            }
        }
    }
    return false;
}

float move_axis(const World& world, Vec3& position, int axis, float amount) {
    if (amount == 0.0f) return 0.0f;
    const auto steps = std::max(1, static_cast<int>(std::ceil(std::abs(amount) / 0.2f)));
    const auto step = amount / steps;
    float accepted = 0.0f;
    for (int i = 0; i < steps; ++i) {
        auto previous = position;
        if (axis == 0) position.x += step;
        else if (axis == 1) position.y += step;
        else position.z += step;
        if (world_collides(world, player_bounds(position))) {
            position = previous;
            break;
        }
        accepted += step;
    }
    return accepted;
}

} // namespace obsidian
