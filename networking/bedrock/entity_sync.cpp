// OBSIDIAN - Entity synchronization implementation.
#include "networking/bedrock/entity_sync.h"
#include "networking/bedrock/bedrock_session.h"

namespace obsidian::net::bedrock {

EntitySync::EntitySync(BedrockSession& session, gameplay::EntityStore& store)
    : store_(store) {
    session.onUnknownPacket =
        [this](uint32_t id, const uint8_t* data, size_t size) {
            handle_packet(id, data, size);
        };
}

void EntitySync::handle_packet(uint32_t packetId, const uint8_t* data, size_t size) {
    using namespace obsidian::gameplay;
    switch (packetId) {
        case IDAddActor: {
            AddActorInfo a;
            if (!parse_add_actor(data, size, a)) return;
            Entity& e = store_.upsert(a.entityRuntimeId);
            e.isPlayer = false;
            e.type = a.entityType;
            e.uniqueId = a.entityUniqueId;
            e.position = {a.x, a.y, a.z};
            e.prevPosition = e.position;
            e.velocity = {a.velX, a.velY, a.velZ};
            e.pitch = a.pitch;
            e.yaw = a.yaw;
            e.headYaw = a.headYaw;
            e.bodyYaw = a.bodyYaw;
            e.updatedMs = nowMs_;
            e.prevUpdatedMs = nowMs_;
            return;
        }
        case IDAddPlayer: {
            AddPlayerInfo a;
            if (!parse_add_player(data, size, a)) return;
            Entity& e = store_.upsert(a.entityRuntimeId);
            e.isPlayer = true;
            e.type = a.username;
            e.uniqueId = a.entityUniqueId;
            e.position = {a.x, a.y, a.z};
            e.prevPosition = e.position;
            e.velocity = {a.velX, a.velY, a.velZ};
            e.pitch = a.pitch;
            e.yaw = a.yaw;
            e.headYaw = a.headYaw;
            e.bodyYaw = a.bodyYaw;
            e.updatedMs = nowMs_;
            e.prevUpdatedMs = nowMs_;
            return;
        }
        case IDMovePlayer: {
            MovePlayerInfo m;
            if (!parse_move_player(data, size, m)) return;
            if (!store_.get(m.entityRuntimeId)) return;
            store_.set_position(m.entityRuntimeId, {m.x, m.y, m.z}, nowMs_);
            store_.set_rotation(m.entityRuntimeId, m.pitch, m.yaw, m.headYaw, m.yaw);
            Entity* e = store_.get(m.entityRuntimeId);
            e->onGround = m.onGround;
            return;
        }
        case IDMoveActorAbsolute: {
            MoveActorAbsoluteInfo m;
            if (!parse_move_actor_absolute(data, size, m)) return;
            if (!store_.get(m.entityRuntimeId)) return;
            store_.set_position(m.entityRuntimeId, {m.x, m.y, m.z}, nowMs_);
            store_.set_rotation(m.entityRuntimeId, m.pitch, m.yaw, m.roll, m.yaw);
            Entity* e = store_.get(m.entityRuntimeId);
            e->onGround = (m.flags & 1) != 0;
            return;
        }
        case IDSetActorMotion: {
            SetActorMotionInfo m;
            if (!parse_set_actor_motion(data, size, m)) return;
            store_.set_velocity(m.entityRuntimeId, {m.velX, m.velY, m.velZ}, nowMs_);
            return;
        }
        case IDRemoveActor: {
            RemoveActorInfo rm;
            if (!parse_remove_actor(data, size, rm)) return;
            // Remove by unique id (RemoveActor carries the unique id).
            for (const auto* e : store_.all())
                if (e->uniqueId == rm.entityUniqueId) store_.remove(e->runtimeId);
            return;
        }
        default:
            return;
    }
}

} // namespace obsidian::net::bedrock
