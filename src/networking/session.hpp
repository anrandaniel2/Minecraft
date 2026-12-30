#pragma once
// Bedrock session state machine over the bridge transport.
//
// Separation of concerns (mirrors the reference architecture): the Go
// core owns RakNet transport, authentication and Bedrock packet
// encryption; this C++ layer owns the client-side session state and
// applies decoded world/player events to the local ChunkStore. Events
// are JSON objects with a "kind" field; binary payloads travel as hex
// strings. The full event catalogue is in docs/NETWORKING.md.
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "../engine/core/event.hpp"
#include "../engine/core/json.hpp"
#include "../gameplay/items.hpp"
#include "../world/block_def.hpp"
#include "../world/chunk_store.hpp"
#include "../world/sub_chunk.hpp"

namespace obsidian {

struct BridgeEvent {
    std::string kind;
    JsonValue payload; // object (may be empty)
};

class IEventTransport {
public:
    virtual ~IEventTransport() = default;
    // Sends one event toward the core. Returns false when disconnected.
    virtual bool send_event(const BridgeEvent& event) = 0;
    // Non-blocking drain of newly arrived events.
    virtual std::vector<BridgeEvent> poll_events() = 0;
    virtual bool connected() const = 0;
};

// In-process transport for tests and offline scripted sessions.
class LoopbackTransport final : public IEventTransport {
public:
    bool send_event(const BridgeEvent& event) override {
        sent_.push_back(event);
        return connected_;
    }
    std::vector<BridgeEvent> poll_events() override {
        std::vector<BridgeEvent> out;
        while (!incoming_.empty()) {
            out.push_back(std::move(incoming_.front()));
            incoming_.pop_front();
        }
        return out;
    }
    bool connected() const override { return connected_; }
    void set_connected(bool v) { connected_ = v; }
    void inject(BridgeEvent event) { incoming_.push_back(std::move(event)); }
    const std::vector<BridgeEvent>& sent() const { return sent_; }
    void clear_sent() { sent_.clear(); }

private:
    std::deque<BridgeEvent> incoming_;
    std::vector<BridgeEvent> sent_;
    bool connected_ = true;
};

enum class SessionState : uint8_t {
    Disconnected,
    RakNetConnecting, // core is handshaking RakNet
    Authenticating,   // core is performing Bedrock login
    InResourcePacks,  // login ok, pack negotiation in progress
    Playing,
    Disconnecting,
};

struct PlayerCorrection {
    Vec3 position{};
    double yaw_degrees = 0.0;
    double pitch_degrees = 0.0;
    bool on_ground = false;
    uint64_t tick = 0;
};

struct SessionCallbacks {
    std::function<void(const PlayerCorrection&)> on_player_correction;
    std::function<void(const std::vector<ItemStack>&)> on_inventory_contents;
    std::function<void(const std::string&)> on_chat;
};

class BedrockSession {
public:
    BedrockSession(IEventTransport& transport, ChunkStore& store,
                   const BlockRegistry& registry, EventBus* bus = nullptr)
        : transport_(transport), store_(store), registry_(registry), bus_(bus) {}

    void set_callbacks(SessionCallbacks callbacks) { callbacks_ = std::move(callbacks); }
    SessionState state() const { return state_; }
    bool playing() const { return state_ == SessionState::Playing; }
    uint64_t local_entity_id() const { return local_entity_id_; }
    int32_t dimension() const { return dimension_; }

    // Begins a connection through the core.
    bool connect_to(const std::string& address, uint16_t port, const std::string& username);
    void disconnect();

    // Drains the transport and advances the state machine. Call once per
    // frame/tick from the application loop.
    void poll();

    // Sends a player-move report for the core to forward to the server.
    bool send_move(const Vec3& position, double yaw_degrees, double pitch_degrees,
                   bool on_ground, uint64_t tick);
    bool send_text(const std::string& message);
    // Resource-pack response forwarded to the core (completed / failed).
    bool send_resource_pack_response(bool completed);

private:
    void handle_event(const BridgeEvent& event);
    void apply_level_chunk(const JsonValue& payload);
    void apply_block_updates(const JsonValue& payload);
    void publish(const std::string& type, int64_t a = 0, int64_t b = 0, int64_t c = 0,
                 const std::string& text = "");

    IEventTransport& transport_;
    ChunkStore& store_;
    const BlockRegistry& registry_;
    EventBus* bus_;
    SessionCallbacks callbacks_;
    SessionState state_ = SessionState::Disconnected;
    uint64_t local_entity_id_ = 0;
    int32_t dimension_ = 0;
    uint32_t default_biome_ = 1;
};

// Hex <-> bytes helpers shared with tools/tests.
std::vector<uint8_t> hex_decode(const std::string& hex);
std::string hex_encode(const std::vector<uint8_t>& bytes);

} // namespace obsidian
