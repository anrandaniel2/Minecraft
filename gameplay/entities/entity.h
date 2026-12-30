// =============================================================================
// OBSIDIAN - Client entity store & interpolation
// -----------------------------------------------------------------------------
// Client-side mirror of server entities: players, mobs, projectiles, items.
// Each entity keeps the two most recent authoritative states so the renderer
// can interpolate between them (smooth motion at the server's tick rate even
// when the client renders at a higher frame rate).
// =============================================================================
#pragma once

#include "engine/core/math/vec.h"
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace obsidian::gameplay {

struct Entity {
    int64_t uniqueId = 0;          // persists across sessions (server-assigned)
    uint64_t runtimeId = 0;        // per-session numeric id (packet key)
    std::string type;              // "minecraft:skeleton" / player username
    bool isPlayer = false;

    // Authoritative state from the server (most recent MovePlayer/SetActorMotion).
    math::vec3 position{0, 0, 0};
    math::vec3 velocity{0, 0, 0};
    math::vec3 prevPosition{0, 0, 0};
    float pitch = 0.f, yaw = 0.f, headYaw = 0.f, bodyYaw = 0.f;
    bool onGround = true;

    // Interpolation bookkeeping (client receive timestamps, ms).
    uint64_t updatedMs = 0;
    uint64_t prevUpdatedMs = 0;
    bool hasVelocity = false;
};

class EntityStore {
public:
    // Spawn or replace an entity from an authoritative snapshot.
    Entity& upsert(uint64_t runtimeId);
    void remove(uint64_t runtimeId);
    Entity* get(uint64_t runtimeId);
    const Entity* get(uint64_t runtimeId) const;
    size_t count() const { return entities_.size(); }

    // Record a new authoritative position: shifts current -> prev, stamps time.
    void set_position(uint64_t runtimeId, const math::vec3& pos, uint64_t nowMs);
    void set_rotation(uint64_t runtimeId, float pitch, float yaw, float headYaw, float bodyYaw);
    void set_velocity(uint64_t runtimeId, const math::vec3& vel, uint64_t nowMs);

    // Visual state: interpolated position between the last two snapshots.
    // interpMs is the client-side interpolation delay (e.g. 100ms).
    math::vec3 interpolated_position(uint64_t runtimeId, uint64_t nowMs,
                                     float interpMs = 100.f) const;

    std::vector<const Entity*> all() const;

private:
    std::unordered_map<uint64_t, Entity> entities_;
};

} // namespace obsidian::gameplay
