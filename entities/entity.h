#pragma once

#include "engine/math.h"

#include <cstdint>
#include <string>
#include <vector>

namespace obsidian {

enum class EntityKind { Player, Zombie, Skeleton, Cow, Item };

struct Entity {
    std::uint64_t id = 0;
    EntityKind kind = EntityKind::Zombie;
    Vec3 position;
    Vec3 velocity;
    float yaw = 0.0f;
    float health = 20.0f;
    std::string name;
};

class EntityManager {
public:
    std::uint64_t spawn(EntityKind kind, const Vec3& position, const std::string& name = {});
    bool remove(std::uint64_t id);
    void clear();
    void update(float delta_seconds);
    const std::vector<Entity>& entities() const { return entities_; }
    std::vector<Entity>& entities() { return entities_; }
    Entity* find(std::uint64_t id);
private:
    std::vector<Entity> entities_;
    std::uint64_t next_id_ = 1;
};

} // namespace obsidian
