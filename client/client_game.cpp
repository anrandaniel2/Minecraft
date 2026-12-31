// OBSIDIAN - Client game integration implementation.
#include "client/client_game.h"

namespace obsidian::client {

using namespace obsidian::net::bedrock;
using namespace obsidian::gameplay;
using namespace obsidian::gameplay::mobile;
using namespace obsidian::world;

ClientGame::ClientGame(RakClient& rak, ChunkManager& world,
                       threading::ThreadPool& pool)
    : rak_(rak), world_(world), pool_(pool),
      player_(world),
      adaptive_(AdaptiveConfig{}),
      lod_(LodConfig{}) {
    // The pipeline starts with the default view distance.
    pipeline_ = new ChunkMeshPipeline(world_, pool_, 8);
}

ClientGame::~ClientGame() {
    // Let any in-flight mesh jobs finish before the world is torn down.
    if (pipeline_) pipeline_->wait_idle();
    delete pipeline_;
    delete entitySync_;
    delete streamer_;
    delete session_;
    pipeline_ = nullptr;
    entitySync_ = nullptr;
    streamer_ = nullptr;
    session_ = nullptr;
}

void ClientGame::start(const std::vector<uint8_t>& connectionRequest) {
    session_ = new BedrockSession(rak_);
    streamer_ = new ChunkStreamer(world_);
    entitySync_ = new EntitySync(*session_, entities_);

    // Wire session callbacks into the game.
    session_->onStartGame = [this](const BedrockSession::GameInfo& info) {
        player_.set_position({info.x, info.y, info.z});
        player_.set_rotation(info.yaw, info.pitch);
        // Tell the server the local player is initialised; it replies with
        // PlayStatus(3) PlayerSpawn.
        ByteWriter slpi;
        slpi.u8(4);
        obsidian::encoding::write_varuint64(slpi, info.entityRuntimeId);
        session_->send(IDSetLocalPlayerAsInitialised, slpi.data());
        on_spawn();
        // The spawn is known: request the initial chunk radius around it.
        ByteWriter w;
        obsidian::encoding::write_varint32(w, adaptive_.state().viewDistance);
        session_->send(IDRequestChunkRadius, w.data());
    };
    session_->onPlayStatus = [this](int32_t status) {
        if (status == 3 /* PlayerSpawn */) spawned_ = true;
    };
    session_->onUnknownPacket = [this](uint32_t id, const uint8_t* data, size_t size) {
        // LevelChunk packets stream world data into the manager.
        if (id == IDLevelChunk) {
            streamer_->handle_level_chunk(data, size);
            return;
        }
        if (id == IDChunkRadiusUpdated) {
            ByteReader r(data, size);
            streamer_->handle_radius_updated((int)obsidian::encoding::read_varint32(r));
            return;
        }
        entitySync_->handle_packet(id, data, size);
    };

    session_->set_deferred_login(connectionRequest);
    // Send the login once the RakNet connection is established.
    rak_.onConnected = [this]() {
        if (session_ && session_->state() == BedrockSession::State::Connected)
            session_->send_deferred_login();
    };
}

void ClientGame::on_spawn() {
    // The spawn position is known; ask for chunks around it.
    streamer_->request_radius(adaptive_.state().viewDistance);
    pipeline_->set_view_distance(adaptive_.state().viewDistance);
}

void ClientGame::tick(double dt, uint64_t nowMs) {
    if (!session_) return;
    // Drive the transport first: ACK/NACK processing and retransmissions.
    rak_.tick(nowMs);

    // Drive the adaptive controller from a synthetic frame-time estimate:
    // mesh budget / view distance adjust to keep the loop responsive.
    AdaptiveState as = adaptive_.on_frame(dt * 1000.0);
    pipeline_->set_view_distance(as.viewDistance);
    pipeline_->set_max_in_flight(as.inFlight);

    // Physics: fixed-timestep sub-steps against the world.
    float step = 0.05f;
    float remaining = (float)dt;
    while (remaining > 0) {
        float s = std::min(step, remaining);
        player_.tick(lastInput_, s);
        remaining -= s;
    }

    // Send movement to the server (MovePlayer) once spawned.
    if (spawned_ && playing()) {
        ByteWriter w;
        obsidian::encoding::write_varuint64(w, session_->game_info().entityRuntimeId);
        w.f32((float)player_.position().x);
        w.f32((float)player_.position().y);
        w.f32((float)player_.position().z);
        w.f32(player_.pitch());
        w.f32(player_.yaw());
        w.f32(player_.yaw()); // headYaw
        w.u8(0);             // mode: normal
        w.u8(player_.on_ground() ? 1 : 0);
        obsidian::encoding::write_varuint64(w, 0); // ridden id
        w.u8(0);                                   // no teleport data
        obsidian::encoding::write_varuint64(w, (uint64_t)(nowMs / 50));
        session_->send(IDMovePlayer, w.data());
    }

    // Streaming: ask for chunks around the player and feed the mesher.
    if (spawned_) {
        int pcx = world::world_to_chunk((int)player_.position().x);
        int pcz = world::world_to_chunk((int)player_.position().z);
        for (int dx = -adaptive_.state().viewDistance; dx <= adaptive_.state().viewDistance;
             ++dx) {
            for (int dz = -adaptive_.state().viewDistance; dz <= adaptive_.state().viewDistance;
                 ++dz) {
                world_.request_chunk(pcx + dx, pcz + dz);
            }
        }
        pipeline_->update(pcx, pcz);
    }

    // Entity interpolation clock + audio tick.
    entitySync_->update(nowMs);
    audio_.tick(dt);
}

} // namespace obsidian::client
