#pragma once
// Collision queries over block shapes. The physics simulator asks for
// the solid AABBs intersecting a swept body box; the chunk-backed
// implementation enumerates only the block cells the swept box touches.
#include <cstdint>
#include <vector>

#include "../engine/core/math.hpp"
#include "../world/block_def.hpp"
#include "../world/sampler.hpp"

namespace obsidian {

class CollisionWorld {
public:
    virtual ~CollisionWorld() = default;
    // All solid boxes (world space) intersecting `region`.
    virtual std::vector<Aabb> colliders_in(const Aabb& region) const = 0;
    virtual uint32_t block_at(int32_t x, int32_t y, int32_t z) const = 0;
    virtual const BlockDef& def_at(int32_t x, int32_t y, int32_t z) const = 0;
};

class ChunkCollisionWorld final : public CollisionWorld {
public:
    ChunkCollisionWorld(const WorldSampler& sampler, const BlockRegistry& registry)
        : sampler_(sampler), registry_(registry) {}

    std::vector<Aabb> colliders_in(const Aabb& region) const override {
        std::vector<Aabb> out;
        int32_t x0 = static_cast<int32_t>(std::floor(region.min.x));
        int32_t x1 = static_cast<int32_t>(std::floor(region.max.x));
        int32_t y0 = static_cast<int32_t>(std::floor(region.min.y));
        int32_t y1 = static_cast<int32_t>(std::floor(region.max.y));
        int32_t z0 = static_cast<int32_t>(std::floor(region.min.z));
        int32_t z1 = static_cast<int32_t>(std::floor(region.max.z));
        for (int32_t y = y0; y <= y1; ++y)
            for (int32_t x = x0; x <= x1; ++x)
                for (int32_t z = z0; z <= z1; ++z) {
                    uint32_t id = sampler_.block_at(x, y, z);
                    const BlockDef& def = registry_.def(id);
                    if (!def.solid) continue; // climbables (ladders) are non-solid; climbing is velocity-driven
                    if (def.is_cross) continue;
                    int count = registry_.box_count(id);
                    for (int i = 0; i < count; ++i) {
                        Aabb box = registry_.box_at(id, i).translated(
                            {static_cast<double>(x), static_cast<double>(y),
                             static_cast<double>(z)});
                        if (box.intersects(region)) out.push_back(box);
                    }
                }
        return out;
    }
    uint32_t block_at(int32_t x, int32_t y, int32_t z) const override {
        return sampler_.block_at(x, y, z);
    }
    const BlockDef& def_at(int32_t x, int32_t y, int32_t z) const override {
        return registry_.def(sampler_.block_at(x, y, z));
    }

private:
    const WorldSampler& sampler_;
    const BlockRegistry& registry_;
};

// AABB helpers shared by physics and entities.
inline Aabb player_aabb(const Vec3& feet, double width, double height) {
    double half = width * 0.5;
    return {{feet.x - half, feet.y, feet.z - half}, {feet.x + half, feet.y + height, feet.z + half}};
}

} // namespace obsidian
