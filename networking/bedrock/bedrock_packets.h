// =============================================================================
// OBSIDIAN - Bedrock protocol packets (session phase)
// -----------------------------------------------------------------------------
// Wire framing: every game packet is [Varuint32 packetID][sub-client byte
// (receiver<<4 | sender)][payload]. Before NetworkSettings the raw RakNet
// message is one batch; after it, the message is a compression header byte
// (0x00 = zlib batch, 0x01 = raw batch) followed by the batch, and the batch
// is a sequence of [Varuint32 length][payload] game packets.
// Layouts captured from the authoritative protocol reference implementations.
// =============================================================================
#pragma once

#include "engine/core/encoding/byte_stream.h"
#include "engine/core/encoding/varint.h"

#include <string>
#include <vector>

namespace obsidian::net::bedrock {

using obsidian::encoding::ByteReader;
using obsidian::encoding::ByteWriter;

// Target Bedrock protocol version (1.21.x line).
constexpr int32_t kBedrockProtocolVersion = 800;

// Game packet IDs (subset; full table in the protocol module).
enum PacketId : uint32_t {
    IDLogin                        = 1,
    IDPlayStatus                   = 2,
    IDServerToClientHandshake      = 3,
    IDClientToServerHandshake      = 4,
    IDDisconnect                   = 5,
    IDResourcePacksInfo            = 6,
    IDResourcePackStack            = 7,
    IDResourcePackClientResponse   = 8,
    IDText                         = 9,
    IDSetTime                      = 10,
    IDStartGame                    = 11,
    IDAddPlayer                    = 12,
    IDAddActor                     = 13,
    IDRemoveActor                  = 14,
    IDAddItemActor                 = 15,
    IDMoveActorAbsolute            = 18,
    IDMovePlayer                   = 19,
    IDUpdateBlock                  = 21,
    IDLevelEvent                   = 25,
    IDActorEvent                   = 27,
    IDUpdateAttributes             = 29,
    IDInventoryTransaction         = 30,
    IDMobEquipment                 = 31,
    IDInteract                     = 33,
    IDBlockPickRequest             = 34,
    IDPlayerAction                 = 36,
    IDSetActorData                 = 39,
    IDSetActorMotion               = 40,
    IDSetHealth                    = 42,
    IDAnimate                      = 44,
    IDRespawn                      = 45,
    IDContainerOpen                = 46,
    IDContainerClose               = 47,
    IDInventoryContent             = 49,
    IDInventorySlot                = 50,
    IDCraftingData                 = 52,
    IDLevelChunk                   = 58,
    IDSetDifficulty                = 60,
    IDChangeDimension              = 61,
    IDSetPlayerGameType            = 62,
    IDPlayerList                   = 63,
    IDRequestChunkRadius           = 69,
    IDChunkRadiusUpdated           = 70,
    IDSetLocalPlayerAsInitialised  = 113,
    IDAvailableActorIdentifiers    = 119,
    IDNetworkChunkPublisherUpdate  = 121,
    IDBiomeDefinitionList          = 122,
    IDLevelSoundEvent              = 123,
    IDNetworkSettings              = 143,
    IDPlayerAuthInput              = 144,
    IDCreativeContent              = 145,
    IDItemStackRequest             = 147,
    IDItemStackResponse            = 148,
    IDSubChunk                     = 174,
    IDSubChunkRequest              = 175,
    IDRequestNetworkSettings       = 193,
};

// --- Packet header -----------------------------------------------------------

struct PacketHeader {
    uint32_t packetId = 0;
    uint8_t receiver = 0; // sub-client (0 = none)
    uint8_t sender = 0;
};

inline void write_packet_header(ByteWriter& w, uint32_t id, uint8_t receiver = 0,
                                uint8_t sender = 0) {
    write_varuint32(w, id);
    w.u8((uint8_t)((receiver << 4) | sender));
}

inline bool read_packet_header(ByteReader& r, PacketHeader& out) {
    out.packetId = read_varuint32(r);
    uint8_t b = r.u8();
    out.receiver = b >> 4;
    out.sender = b & 0xF;
    return true;
}

// --- Payload encoders (packet id + header are added by the session) ----------

// Big-endian int32 (used by Login/RequestNetworkSettings/PlayStatus).
inline void write_be_i32(ByteWriter& w, int32_t v) {
    uint32_t u = (uint32_t)v;
    w.u8((uint8_t)((u >> 24) & 0xFF));
    w.u8((uint8_t)((u >> 16) & 0xFF));
    w.u8((uint8_t)((u >> 8) & 0xFF));
    w.u8((uint8_t)(u & 0xFF));
}

// Big-endian int32 read.
inline int32_t read_be_i32(ByteReader& r) {
    uint32_t u = ((uint32_t)r.u8() << 24) | ((uint32_t)r.u8() << 16) |
                 ((uint32_t)r.u8() << 8) | r.u8();
    return (int32_t)u;
}

// RequestNetworkSettings: BEInt32 protocol version.
inline void write_request_network_settings(ByteWriter& w, int32_t protocol) {
    write_be_i32(w, protocol);
}

// Login: BEInt32 protocol + connection request blob (JWT chain payload).
inline void write_login(ByteWriter& w, int32_t protocol,
                        const std::vector<uint8_t>& connectionRequest) {
    write_be_i32(w, protocol);
    write_varuint32(w, (uint32_t)connectionRequest.size());
    w.bytes(connectionRequest.data(), connectionRequest.size());
}

// ResourcePackClientResponse.
enum ResourcePackResponse : uint8_t {
    RPResponseNone = 0,
    RPResponseRefused = 1,
    RPResponseSendPacks = 2,
    RPResponseHaveAllPacks = 3,
    RPResponseCompleted = 4,
};
inline void write_resource_pack_client_response(ByteWriter& w, uint8_t response) {
    w.u8(response);
}

// --- Payload decoders --------------------------------------------------------

struct PlayStatusPayload {
    int32_t status = 0;
};
inline bool parse_play_status(const uint8_t* data, size_t size, PlayStatusPayload& out) {
    if (size < 4) return false;
    ByteReader r(data, size);
    out.status = read_be_i32(r);
    return true;
}

struct NetworkSettingsPayload {
    uint16_t compressionThreshold = 0;
    uint16_t compressionAlgorithm = 0; // 0 = zlib/flate, 0xffff = none
    bool clientThrottle = false;
    uint8_t clientThrottleThreshold = 0;
    float clientThrottleScalar = 0.f;
    uint8_t sctpRecoveryProfile = 0;
};
inline bool parse_network_settings(const uint8_t* data, size_t size,
                                   NetworkSettingsPayload& out) {
    if (size < 11) return false;
    ByteReader r(data, size);
    out.compressionThreshold = r.u16();
    out.compressionAlgorithm = r.u16();
    out.clientThrottle = r.u8() != 0;
    out.clientThrottleThreshold = r.u8();
    out.clientThrottleScalar = r.f32();
    out.sctpRecoveryProfile = r.u8();
    return true;
}

struct StartGameInfo {
    int64_t entityUniqueId = 0;
    uint64_t entityRuntimeId = 0;
    int32_t playerGameMode = 0;
    float playerX = 0, playerY = 0, playerZ = 0;
    float pitch = 0, yaw = 0;
    int32_t dimension = 0;
    // Everything after the parsed prefix (game rules, item palette, ...) is
    // retained for the systems that consume it in later milestones.
    size_t consumed = 0;
};
// Parses the leading fields of StartGame (id-independent).
inline bool parse_start_game_prefix(const uint8_t* data, size_t size, StartGameInfo& out) {
    try {
        ByteReader r(data, size);
        out.entityUniqueId = read_varint64(r);
        out.entityRuntimeId = read_varuint64(r);
        out.playerGameMode = read_varint32(r);
        out.playerX = r.f32();
        out.playerY = r.f32();
        out.playerZ = r.f32();
        out.pitch = r.f32();
        out.yaw = r.f32();
        out.dimension = read_varint32(r);
        out.consumed = r.pos();
        return true;
    } catch (...) {
        return false;
    }
}

struct SetLocalPlayerInitialised {
    uint8_t action = 0;
    uint64_t runtimeId = 0;
};
inline bool parse_set_local_player_initialised(const uint8_t* data, size_t size,
                                               SetLocalPlayerInitialised& out) {
    if (size < 1) return false;
    ByteReader r(data, size);
    out.action = r.u8();
    out.runtimeId = read_varuint64(r);
    return true;
}

// Chat/Text message (subset shared by client & server in this milestone).
struct TextPayload {
    uint8_t type = 0; // 1 = chat
    std::string source;
    std::string message;
};
inline void write_text_chat(ByteWriter& w, const std::string& source,
                            const std::string& message) {
    w.u8(1); // TextTypeChat
    w.u8(0); // needsTranslation = false
    ByteWriter s;
    s.string(source);
    s.string(message);
    w.raw(s.data());
}
inline bool parse_text(const uint8_t* data, size_t size, TextPayload& out) {
    if (size < 3) return false;
    ByteReader r(data, size);
    out.type = r.u8();
    r.u8(); // needsTranslation
    if (out.type == 1) { // chat: source + message
        out.source = r.string();
        out.message = r.string();
    } else {
        out.message = r.string();
    }
    return true;
}

// --- Entity packets (prefix parsers; trailing metadata/links stay opaque) ----

struct AddActorInfo {
    int64_t entityUniqueId = 0;
    uint64_t entityRuntimeId = 0;
    std::string entityType;
    float x = 0, y = 0, z = 0;
    float velX = 0, velY = 0, velZ = 0;
    float pitch = 0, yaw = 0, headYaw = 0, bodyYaw = 0;
};
inline bool parse_add_actor(const uint8_t* data, size_t size, AddActorInfo& out) {
    try {
        ByteReader r(data, size);
        out.entityUniqueId = read_varint64(r);
        out.entityRuntimeId = read_varuint64(r);
        out.entityType = r.string();
        out.x = r.f32(); out.y = r.f32(); out.z = r.f32();
        out.velX = r.f32(); out.velY = r.f32(); out.velZ = r.f32();
        out.pitch = r.f32(); out.yaw = r.f32();
        out.headYaw = r.f32(); out.bodyYaw = r.f32();
        return true;
    } catch (...) {
        return false;
    }
}

struct AddPlayerInfo {
    std::string username;
    int64_t entityUniqueId = 0;
    uint64_t entityRuntimeId = 0;
    float x = 0, y = 0, z = 0;
    float velX = 0, velY = 0, velZ = 0;
    float pitch = 0, yaw = 0, headYaw = 0, bodyYaw = 0;
};
inline bool parse_add_player(const uint8_t* data, size_t size, AddPlayerInfo& out) {
    try {
        ByteReader r(data, size);
        r.skip(16); // client UUID (binary)
        out.username = r.string();
        out.entityUniqueId = read_varint64(r);
        out.entityRuntimeId = read_varuint64(r);
        r.string(); // platform chat id
        out.x = r.f32(); out.y = r.f32(); out.z = r.f32();
        out.velX = r.f32(); out.velY = r.f32(); out.velZ = r.f32();
        out.pitch = r.f32(); out.yaw = r.f32();
        out.headYaw = r.f32(); out.bodyYaw = r.f32();
        return true;
    } catch (...) {
        return false;
    }
}

struct MovePlayerInfo {
    uint64_t entityRuntimeId = 0;
    float x = 0, y = 0, z = 0;
    float pitch = 0, yaw = 0, headYaw = 0;
    uint8_t mode = 0; // 0 normal, 1 reset, 2 teleport, 3 rotation
    bool onGround = false;
    uint64_t tick = 0;
};
inline bool parse_move_player(const uint8_t* data, size_t size, MovePlayerInfo& out) {
    try {
        ByteReader r(data, size);
        out.entityRuntimeId = read_varuint64(r);
        out.x = r.f32(); out.y = r.f32(); out.z = r.f32();
        out.pitch = r.f32(); out.yaw = r.f32(); out.headYaw = r.f32();
        out.mode = r.u8();
        out.onGround = r.u8() != 0;
        read_varuint64(r); // ridden entity runtime id (unused client-side here)
        if (r.has(1)) {
            uint8_t hasTeleport = r.u8();
            if (hasTeleport) r.skip(5); // teleport cause + source type (u32+u8)
        }
        out.tick = read_varuint64(r);
        return true;
    } catch (...) {
        return false;
    }
}

struct MoveActorAbsoluteInfo {
    uint64_t entityRuntimeId = 0;
    uint8_t flags = 0; // bit0 onGround, bit1 teleport
    float x = 0, y = 0, z = 0;
    float pitch = 0, yaw = 0, roll = 0;
};
// ByteFloat: server writes (int8)(v * 256 / 360); decode accordingly.
inline float byte_float(int8_t v) { return (float)v * 360.0f / 256.0f; }
inline bool parse_move_actor_absolute(const uint8_t* data, size_t size,
                                      MoveActorAbsoluteInfo& out) {
    try {
        ByteReader r(data, size);
        out.entityRuntimeId = read_varuint64(r);
        out.flags = r.u8();
        out.x = r.f32(); out.y = r.f32(); out.z = r.f32();
        out.pitch = byte_float((int8_t)r.u8());
        out.yaw = byte_float((int8_t)r.u8());
        out.roll = byte_float((int8_t)r.u8());
        return true;
    } catch (...) {
        return false;
    }
}

struct SetActorMotionInfo {
    uint64_t entityRuntimeId = 0;
    float velX = 0, velY = 0, velZ = 0;
    uint64_t tick = 0;
};
inline bool parse_set_actor_motion(const uint8_t* data, size_t size, SetActorMotionInfo& out) {
    try {
        ByteReader r(data, size);
        out.entityRuntimeId = read_varuint64(r);
        out.velX = r.f32(); out.velY = r.f32(); out.velZ = r.f32();
        out.tick = read_varuint64(r);
        return true;
    } catch (...) {
        return false;
    }
}

struct RemoveActorInfo {
    int64_t entityUniqueId = 0;
};
inline bool parse_remove_actor(const uint8_t* data, size_t size, RemoveActorInfo& out) {
    try {
        ByteReader r(data, size);
        out.entityUniqueId = read_varint64(r);
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace obsidian::net::bedrock
