#include "entities/entity.h"

#include <algorithm>

namespace obsidian {

std::uint64_t EntityManager::spawn(EntityKind kind, const Vec3& position, const std::string& name) {
    const auto id = next_id_++;
    Entity entity;
    entity.id = id;
    entity.kind = kind;
    entity.position = position;
    entity.name = name.empty() ? (kind == EntityKind::Zombie ? "Zombie" : "Entity") : name;
    entities_.push_back(std::move(entity));
    return id;
}

bool EntityManager::remove(std::uint64_t id) {
    const auto old_size = entities_.size();
    entities_.erase(std::remove_if(entities_.begin(), entities_.end(), [id](const auto& entity) {
        return entity.id == id;
    }), entities_.end());
    return entities_.size() != old_size;
}

void EntityManager::clear() { entities_.clear(); }

void EntityManager::update(float delta_seconds) {
    for (auto& entity : entities_) {
        if (entity.kind == EntityKind::Item) {
            entity.position.y += std::sin(entity.position.x * 2.0f + entity.position.z) * delta_seconds * 0.1f;
        } else {
            entity.position += entity.velocity * delta_seconds;
            entity.velocity.x *= std::max(0.0f, 1.0f - delta_seconds * 4.0f);
            entity.velocity.z *= std::max(0.0f, 1.0f - delta_seconds * 4.0f);
        }
    }
}

Entity* EntityManager::find(std::uint64_t id) {
    const auto it = std::find_if(entities_.begin(), entities_.end(), [id](const auto& entity) {
        return entity.id == id;
    });
    return it == entities_.end() ? nullptr : &*it;
}

} // namespace obsidian
