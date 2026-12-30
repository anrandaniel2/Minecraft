#pragma once
// Bedrock packet ids used by the bridge contract. The encrypted Bedrock
// session (login JWT, ECDH, packet encryption) is owned by the Go core;
// Obsidian consumes decoded game events from it. These ids document the
// mapping the bridge performs and exist so tools/tests share one table.
// Values follow the public Bedrock protocol id assignments; the bridge
// implementation pins its own table and must be kept in sync (see
// docs/NETWORKING.md).
#include <cstdint>

namespace obsidian::bedrock_packet {
inline constexpr uint8_t kLogin = 0x01;
inline constexpr uint8_t kPlayStatus = 0x02;
inline constexpr uint8_t kServerToClientHandshake = 0x03;
inline constexpr uint8_t kClientToServerHandshake = 0x04;
inline constexpr uint8_t kDisconnect = 0x05;
inline constexpr uint8_t kResourcePacksInfo = 0x06;
inline constexpr uint8_t kResourcePackStack = 0x07;
inline constexpr uint8_t kResourcePackClientResponse = 0x08;
inline constexpr uint8_t kText = 0x09;
inline constexpr uint8_t kStartGame = 0x0B;
inline constexpr uint8_t kSetCommandsEnabledPacket = 0x0C;
inline constexpr uint8_t kUpdateBlock = 0x15;
inline constexpr uint8_t kMovePlayer = 0x13;
inline constexpr uint8_t kLevelEvent = 0x1A;
inline constexpr uint8_t kBlockEvent = 0x1B;
inline constexpr uint8_t kAddActor = 0x1C;
inline constexpr uint8_t kRemoveActor = 0x1E;
inline constexpr uint8_t kLevelChunk = 0x3A;
inline constexpr uint8_t kSetSpawnPosition = 0x2B;
inline constexpr uint8_t kInventoryContent = 0x31;
inline constexpr uint8_t kMobEquipment = 0x2B + 2;
inline constexpr uint8_t kSubChunk = 0x4A;
inline constexpr uint8_t kUpdateSubChunkBlocksPacket = 0x72;
} // namespace obsidian::bedrock_packet
