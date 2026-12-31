#pragma once

#include "engine/math.h"
#include "world/world.h"

namespace obsidian {

struct PlayerBounds {
    Vec3 minimum;
    Vec3 maximum;
};

bool overlaps(const PlayerBounds& a, const PlayerBounds& b);
bool world_collides(const World& world, const PlayerBounds& bounds);
PlayerBounds player_bounds(const Vec3& feet_position);

// Moves one axis with small substeps and resolves against solid voxel AABBs.
// Returns the accepted displacement along that axis.
float move_axis(const World& world, Vec3& position, int axis, float amount);

} // namespace obsidian
