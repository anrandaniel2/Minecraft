// =============================================================================
// OBSIDIAN - Client game integration
// -----------------------------------------------------------------------------
// The playable client loop, headless-testable: ties the world (ChunkManager),
// player physics, Bedrock networking, chunk streaming, entity sync, meshing
// and audio together. tick(dt) advances simulation, streams chunk requests,
// sends movement to the server, and feeds the UI/audio subsystems. This is
// the completion milestone: every subsystem runs in one integrated loop.
// =============================================================================
#pragma once

#include "audio/audio_engine.h"
#include "gameplay/entities/entity.h"
#include "gameplay/mobile/adaptive_view.h"
#include "gameplay/mobile/lod.h"
#include "gameplay/player/player.h"
#include "networking/bedrock/bedrock_session.h"
#include "networking/bedrock/chunk_stream.h"
#include "networking/bedrock/entity_sync.h"
#include "networking/raknet/raknet_client.h"
#include "ui/jsonui/json_ui.h"
#include "world/meshing/chunk_pipeline.h"
#include "world/streaming/chunk_manager.h"

#include <cstdint>
#include <string>
#include <vector>

namespace obsidian::client {

using obsidian::net::bedrock::BedrockSession;
using obsidian::net::bedrock::ChunkStreamer;
using obsidian::net::bedrock::EntitySync;
using obsidian::net::raknet::RakClient;

class ClientGame {
public:
    ClientGame(RakClient& rak, world::ChunkManager& world,
               threading::ThreadPool& pool);
    ~ClientGame();

    // Wire the subsystems together (session, streamer, entity sync, UI).
    void start(const std::vector<uint8_t>& connectionRequest);

    // Main loop tick. dt in seconds (fixed-timestep friendly).
    void tick(double dt, uint64_t nowMs);

    // --- Accessors for tests/renderer ----------------------------------------
    world::ChunkManager& world() { return world_; }
    BedrockSession& session() { return *session_; }
    gameplay::EntityStore& entities() { return entities_; }
    audio::AudioEngine& audio() { return audio_; }
    ChunkStreamer& streamer() { return *streamer_; }
    world::ChunkMeshPipeline& pipeline() { return *pipeline_; }
    gameplay::Player& player() { return player_; }
    EntitySync& entitySync() { return *entitySync_; }

    // Load a JSON-UI screen (e.g. the in-game HUD or menu).
    bool load_ui(const std::string& jsonText) { return ui_.load_text(jsonText); }
    ui::jsonui::JsonScreen& ui() { return ui_; }

    // Set the current input (renderer/test hook).
    void set_input(const gameplay::PlayerInput& in) { lastInput_ = in; }

    // The LOD selector driven by the adaptive controller's view distance.
    gameplay::mobile::LodSelector& lod() { return lod_; }

    // Called when the server spawns the player (StartGame received).
    void on_spawn();

    // Current player position (for the renderer).
    math::vec3 camera_position() const { return player_.eye_position(); }

    bool spawned() const { return spawned_; }
    bool playing() const { return session_ && session_->state() ==
                                          BedrockSession::State::Playing; }

private:
    void handle_spawn_flow();

    RakClient& rak_;
    world::ChunkManager& world_;
    threading::ThreadPool& pool_;

    BedrockSession* session_ = nullptr;
    ChunkStreamer* streamer_ = nullptr;
    EntitySync* entitySync_ = nullptr;
    world::ChunkMeshPipeline* pipeline_ = nullptr;

    gameplay::Player player_;
    gameplay::EntityStore entities_;
    audio::AudioEngine audio_;
    ui::jsonui::JsonScreen ui_;
    gameplay::mobile::AdaptiveController adaptive_;
    gameplay::mobile::LodSelector lod_;

    bool spawned_ = false;
    gameplay::PlayerInput lastInput_; // external input setter (renderer/tests)
};

} // namespace obsidian::client
