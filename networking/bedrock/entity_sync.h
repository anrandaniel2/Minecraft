// =============================================================================
// OBSIDIAN - Entity synchronization (session packets -> client entity store)
// -----------------------------------------------------------------------------
// Subscribes to the session's unhandled-packet stream and mirrors server
// entity state into the client EntityStore: spawn (AddActor/AddPlayer),
// movement (MovePlayer/MoveActorAbsolute), velocity (SetActorMotion) and
// despawn (RemoveActor).
// =============================================================================
#pragma once

#include "gameplay/entities/entity.h"
#include "networking/bedrock/bedrock_packets.h"

#include <cstdint>

namespace obsidian::net::bedrock {

class BedrockSession;

class EntitySync {
public:
    EntitySync(BedrockSession& session, gameplay::EntityStore& store);

    // Drives the interpolation clock; call once per frame with wall/game time.
    void update(uint64_t nowMs) { nowMs_ = nowMs; }

    // The session callback must forward unhandled packets here.
    void handle_packet(uint32_t packetId, const uint8_t* data, size_t size);

    uint64_t now() const { return nowMs_; }

private:
    gameplay::EntityStore& store_;
    uint64_t nowMs_ = 0;
};

} // namespace obsidian::net::bedrock
