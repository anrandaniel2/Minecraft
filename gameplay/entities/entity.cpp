// OBSIDIAN - Client entity store implementation.
#include "gameplay/entities/entity.h"

#include <algorithm>
#include <cmath>

namespace obsidian::gameplay {

Entity& EntityStore::upsert(uint64_t runtimeId) {
    Entity& e = entities_[runtimeId];
    e.runtimeId = runtimeId;
    return e;
}

void EntityStore::remove(uint64_t runtimeId) { entities_.erase(runtimeId); }

Entity* EntityStore::get(uint64_t runtimeId) {
    auto it = entities_.find(runtimeId);
    return it == entities_.end() ? nullptr : &it->second;
}
const Entity* EntityStore::get(uint64_t runtimeId) const {
    auto it = entities_.find(runtimeId);
    return it == entities_.end() ? nullptr : &it->second;
}

void EntityStore::set_position(uint64_t runtimeId, const math::vec3& pos, uint64_t nowMs) {
    Entity& e = entities_[runtimeId];
    e.runtimeId = runtimeId;
    e.prevPosition = e.position;
    e.prevUpdatedMs = e.updatedMs;
    e.position = pos;
    e.updatedMs = nowMs;
    if (e.prevUpdatedMs == 0) {
        e.prevPosition = pos; // first snapshot: no motion yet
        e.prevUpdatedMs = nowMs;
    }
}

void EntityStore::set_rotation(uint64_t runtimeId, float pitch, float yaw, float headYaw,
                               float bodyYaw) {
    Entity& e = entities_[runtimeId];
    e.runtimeId = runtimeId;
    e.pitch = pitch;
    e.yaw = yaw;
    e.headYaw = headYaw;
    e.bodyYaw = bodyYaw;
}

void EntityStore::set_velocity(uint64_t runtimeId, const math::vec3& vel, uint64_t nowMs) {
    Entity& e = entities_[runtimeId];
    e.runtimeId = runtimeId;
    e.velocity = vel;
    e.hasVelocity = true;
    e.updatedMs = nowMs;
}

math::vec3 EntityStore::interpolated_position(uint64_t runtimeId, uint64_t nowMs,
                                              float interpMs) const {
    const Entity* e = get(runtimeId);
    if (!e) return {0, 0, 0};
    // Blend from prev to curr over the interpolation window: t spans 0 at
    // prevUpdatedMs to 1 at updatedMs. interpMs renders the state slightly
    // behind the newest snapshot to avoid latency.
    float span = (float)(e->updatedMs - e->prevUpdatedMs);
    if (span <= 0.0001f) return e->position;
    // Signed arithmetic: nowMs may be behind updatedMs (packet just arrived).
    float age = (float)(int64_t)nowMs - (float)(int64_t)e->prevUpdatedMs - interpMs;
    float t = std::clamp(age / span, 0.0f, 1.0f);
    return e->prevPosition + (e->position - e->prevPosition) * t;
}

std::vector<const Entity*> EntityStore::all() const {
    std::vector<const Entity*> out;
    out.reserve(entities_.size());
    for (const auto& [id, e] : entities_) out.push_back(&e);
    return out;
}

} // namespace obsidian::gameplay
