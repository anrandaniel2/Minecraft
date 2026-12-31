// =============================================================================
// OBSIDIAN - Bedrock client session (protocol layer over RakNet)
// -----------------------------------------------------------------------------
// Drives the login handshake: RequestNetworkSettings -> NetworkSettings ->
// Login -> PlayStatus(LoginSuccess) -> resource-pack exchange -> StartGame ->
// SetLocalPlayerAsInitialised -> spawn. Handles game-packet framing (header +
// batching + zlib compression gate) so gameplay code sends/receives plain
// packet payloads. Encryption handshake hooks in at ServerToClientHandshake.
// =============================================================================
#pragma once

#include "networking/bedrock/bedrock_packets.h"
#include "networking/raknet/raknet_client.h"

#include <functional>
#include <string>
#include <vector>

namespace obsidian::net::bedrock {

// Compression state negotiated via NetworkSettings.
struct CompressionState {
    bool enabled = false;
    uint16_t threshold = 0;
    uint16_t algorithm = 0; // 0 = zlib/flate
};

// --- Frame codec -------------------------------------------------------------

// Encode game packets into one RakNet message body (compression applied when
// enabled and the batch exceeds the threshold).
std::vector<uint8_t> encode_frame(const std::vector<std::vector<uint8_t>>& payloads,
                                  const CompressionState& compression);

// Decode a RakNet message body into game-packet payloads. Compressed messages
// inflate through the native zlib decoder.
bool decode_frame(const uint8_t* data, size_t size, const CompressionState& compression,
                  std::vector<std::vector<uint8_t>>& out);

class BedrockSession {
public:
    enum class State : uint8_t {
        Connected = 0,   // RakNet up, nothing sent yet
        LoginSent,
        PacksPending,    // waiting for resource pack info
        StartGamePending,
        SpawnPending,    // SetLocalPlayerAsInitialised seen, spawn ack pending
        Playing,
        Closed,
    };

    struct GameInfo {
        int64_t entityUniqueId = 0;
        uint64_t entityRuntimeId = 0;
        int32_t playerGameMode = 0;
        float x = 0, y = 0, z = 0;
        float pitch = 0, yaw = 0;
        int32_t dimension = 0;
    };

    explicit BedrockSession(raknet::RakClient& rak);

    // --- Lifecycle -------------------------------------------------------------
    // Send the login: connection request blob (auth JWT payload; offline client
    // supplies a locally-built minimal blob until auth integration lands).
    void login(const std::vector<uint8_t>& connectionRequest);
    // Defer the login until the RakNet connection is up.
    void set_deferred_login(const std::vector<uint8_t>& connectionRequest);
    void send_deferred_login();
    void disconnect(const std::string& reason);
    void tick(uint64_t nowMs);

    // --- Packet I/O ------------------------------------------------------------
    // Send one game packet (payload excludes the packet header).
    void send(uint32_t packetId, const std::vector<uint8_t>& payload);
    void send_chat(const std::string& message);

    // Feed one RakNet app payload (the RakClient onPacket callback routes here).
    void handle_raknet_payload(const uint8_t* data, size_t size);

    // --- Callbacks -------------------------------------------------------------
    std::function<void(int32_t status)> onPlayStatus;
    std::function<void(const GameInfo&)> onStartGame;
    std::function<void(const TextPayload&)> onText;
    std::function<void(const std::string&)> onDisconnected;
    std::function<void(uint32_t packetId, const uint8_t* data, size_t size)> onUnknownPacket;

    // --- Introspection ---------------------------------------------------------
    State state() const { return state_; }
    const GameInfo& game_info() const { return game_; }
    const CompressionState& compression() const { return compression_; }

    // Spawn acknowledgement: client sends SetLocalPlayerAsInitialised(4) once
    // world loading completes; call when the client finishes loading.
    void complete_spawn();

private:
    void handle_game_packet(const std::vector<uint8_t>& payload);
    void handle_game_packet_body(uint32_t id, const uint8_t* data, size_t size);
    void send_login_sequence();

    raknet::RakClient& rak_;
    CompressionState compression_;
    State state_ = State::Connected;
    GameInfo game_{};
    uint64_t runtimeId_ = 0;
    std::string lastDisconnect_;
    std::vector<uint8_t> login_blob_;    // connection request, sent after NetworkSettings
    bool login_deferred_ = false;       // login held until RakNet connects
};

} // namespace obsidian::net::bedrock
