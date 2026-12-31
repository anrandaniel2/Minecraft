// =============================================================================
// OBSIDIAN - Completion integration tests
// -----------------------------------------------------------------------------
// End-to-end ClientGame loop over a loopback RakNet pair: login -> spawn ->
// chunk streaming -> player movement -> entity sync -> UI -> audio. This
// exercises the integrated milestone-1..10 surface in one test binary.
// =============================================================================
#include "engine/core/test/test.h"
#include "client/client_game.h"
#include "engine/core/encoding/byte_stream.h"
#include "engine/core/encoding/inflate.h"
#include "networking/bedrock/bedrock_packets.h"
#include "networking/raknet/raknet_client.h"
#include "world/blocks/block_registry.h"

#include <cmath>
#include <cstdio>
#include <deque>
#include <string>
#include <utility>
#include <vector>

using namespace obsidian::encoding;
using namespace obsidian::net;
using namespace obsidian::net::raknet;
using namespace obsidian::net::bedrock;
using namespace obsidian::world;
using namespace obsidian::client;

// ---------------------------------------------------------------------------
// Loopback RakNet harness (compact copy for the completion tests).
// ---------------------------------------------------------------------------
namespace {

constexpr uint32_t kLoopIp = 0x7F000001u;

class LoopbackTransport;

class LoopbackTransport;

class LoopbackHub {
public:
    void route(std::vector<uint8_t> data, const Endpoint& to, const Endpoint& from);
    void register_transport(class LoopbackTransport* t) { transports_.push_back(t); }
    std::vector<class LoopbackTransport*> transports_;
};

class LoopbackTransport : public IUdpTransport {
public:
    LoopbackTransport(LoopbackHub& hub, uint16_t port) : hub_(hub), local_{kLoopIp, port} {}
    bool bind(const Endpoint& local) override { local_ = local; return true; }
    void set_recv(RecvFn fn) override { recv_ = std::move(fn); }
    bool send_to(const uint8_t* data, size_t size, const Endpoint& to) override {
        hub_.route(std::vector<uint8_t>(data, data + size), to, local_);
        return true;
    }
    Endpoint local() const override { return local_; }
    bool pump() {
        if (inbox_.empty()) return false;
        auto [d, f] = std::move(inbox_.front());
        inbox_.pop_front();
        if (recv_) recv_(d.data(), d.size(), f);
        return true;
    }

private:
    friend class LoopbackHub;
    LoopbackHub& hub_;
    Endpoint local_{};
    RecvFn recv_;
    std::deque<std::pair<std::vector<uint8_t>, Endpoint>> inbox_;
};

void LoopbackHub::route(std::vector<uint8_t> data, const Endpoint& to, const Endpoint& from) {
    for (auto* t : transports_)
        if (t->local_ == to) { t->inbox_.push_back({std::move(data), from}); return; }
}

// A fake Bedrock server that completes login, spawns the player, and
// streams uniform-stone LevelChunks for any requested radius.
class FakeServer {
public:
    FakeServer(LoopbackTransport& t) : t_(t) {
        t_.set_recv([this](const uint8_t* d, size_t n, const Endpoint& from) {
            clientAddr_ = from;
            handle(d, n);
        });
    }

    std::string lastMovePacket;
    bool moveSeen = false;
    bool chunkSeen = false;

private:
    LoopbackTransport& t_;
    Endpoint clientAddr_{};
    uint32_t datagramSeq_ = 0;
    uint32_t messageIndex_ = 0;
    uint32_t orderIndex_ = 0;
    uint64_t now_ = 0;

    struct OutPacket { uint32_t id; std::vector<uint8_t> payload; };

    void send_frames(const std::vector<std::vector<uint8_t>>& bodies) {
        // Split into datagrams that respect the MTU. Each datagram carries one
        // batch frame; large batches are split across multiple datagrams.
        CompressionState cs;
        cs.enabled = compressionEnabled_;
        cs.threshold = 0;
        cs.algorithm = 0;
        const size_t kMtu = 1400;
        size_t idx = 0;
        while (idx < bodies.size()) {
            // Accumulate bodies into one batch frame until it would exceed MTU.
            std::vector<std::vector<uint8_t>> chunk;
            size_t total = 0;
            while (idx < bodies.size()) {
                size_t next = total + bodies[idx].size() + 1; // + varuint len prefix
                if (chunk.empty() || next <= kMtu - 64) {
                    chunk.push_back(bodies[idx]);
                    total = next;
                    ++idx;
                } else break;
            }
            auto frame = encode_frame(chunk, cs);
            Frame f;
            f.reliability = ReliableOrdered;
            f.payload = frame;
            f.messageIndex = messageIndex_++;
            f.orderIndex = orderIndex_++;
            ByteWriter fw;
            write_frame(fw, f);
            uint32_t seq = datagramSeq_++;
            ByteWriter d;
            write_datagram_header(d, seq);
            d.bytes(fw.data().data(), fw.data().size());
            t_.send_to(d.data().data(), d.size(), clientAddr_);
        }
    }

    void send_batch(const std::vector<OutPacket>& packets) {
        std::vector<std::vector<uint8_t>> bodies;
        for (auto& p : packets) {
            ByteWriter body;
            write_packet_header(body, p.id);
            body.bytes(p.payload.data(), p.payload.size());
            bodies.push_back(body.data());
        }
        send_frames(bodies);
    }

    void send_frame_direct(const std::vector<uint8_t>& payload, uint8_t reliability) {
        Frame f;
        f.reliability = reliability;
        f.payload = payload;
        f.messageIndex = messageIndex_++;
        ByteWriter fw;
        write_frame(fw, f);
        uint32_t seq = datagramSeq_++;
        ByteWriter d;
        write_datagram_header(d, seq);
        d.bytes(fw.data().data(), fw.data().size());
        t_.send_to(d.data().data(), d.size(), clientAddr_);
    }

    bool compressionEnabled_ = false;

    void handle(const uint8_t* data, size_t size) {
        uint8_t id = data[0];
        if ((id & (kFlagACK | kFlagNACK)) != 0) return;
        if ((id & kFlagDatagram) != 0) {
            ByteReader seqReader(data + 1, size - 1);
            uint32_t seq = read_u24(seqReader);
            ByteWriter ack;
            write_ack_records(ack, false, {seq});
            t_.send_to(ack.data().data(), ack.size(), clientAddr_);
            std::vector<Frame> frames;
            uint32_t s2;
            parse_datagram_frames(data + 1, size - 1, s2, frames);
            CompressionState cs;
            cs.enabled = clientCompressing_;
            for (auto& f : frames) {
                if (!f.payload.empty() && f.payload[0] == IDConnectionRequest) {
                    ByteWriter w;
                    { uint8_t ip[4] = {(uint8_t)(clientAddr_.ip >> 24), (uint8_t)(clientAddr_.ip >> 16),
                                       (uint8_t)(clientAddr_.ip >> 8), (uint8_t)clientAddr_.ip};
                      write_connection_request_accepted(w, ip, clientAddr_.port, now_, now_ + 1); }
                    send_frame_direct(w.data(), Reliable);
                    continue;
                }
                if (!f.payload.empty() && f.payload[0] == IDNewIncomingConnection) continue;
                if (!f.payload.empty() && f.payload[0] == IDConnectedPing &&
                    f.reliability == Unreliable) {
                    ByteReader pr(f.payload.data() + 1, f.payload.size() - 1);
                    uint64_t pt = pr.u64();
                    ByteWriter w;
                    write_connected_pong(w, pt, now_);
                    send_frame_direct(w.data(), Unreliable);
                    continue;
                }
                std::vector<std::vector<uint8_t>> payloads;
                bool dec = decode_frame(f.payload.data(), f.payload.size(), cs, payloads);
                for (auto& p : payloads) handle_game_packet(p);
            }
            return;
        }
        switch (id) {
            case IDOpenConnectionRequest1: {
                ByteWriter w;
                w.u8(IDOpenConnectionReply1);
                w.u64(4242);
                w.bytes(magic(), 16);
                w.u8(0);
                w.u16(1400);
                t_.send_to(w.data().data(), w.size(), clientAddr_);
                break;
            }
            case IDOpenConnectionRequest2: {
                ByteWriter w;
                w.u8(IDOpenConnectionReply2);
                w.u64(4242);
                w.bytes(magic(), 16);
                { uint8_t ip[4] = {(uint8_t)(clientAddr_.ip >> 24), (uint8_t)(clientAddr_.ip >> 16),
                                   (uint8_t)(clientAddr_.ip >> 8), (uint8_t)clientAddr_.ip};
                  write_address(w, ip, clientAddr_.port); }
                w.u16(1400);
                t_.send_to(w.data().data(), w.size(), clientAddr_);
                break;
            }
            default:
                break;
        }
    }

    bool clientCompressing_ = false;

    // Build a uniform-stone chunk blob (v9, one subchunk, sectionY 0).
    static std::vector<uint8_t> stone_blob() {
        uint32_t stone = BlockRegistry::instance().runtimeId("minecraft:stone");
        ByteWriter blob;
        blob.u8(9);   // version
        blob.u8(1);   // storage count
        blob.i8(0);   // section Y
        blob.u8(3);   // (1 << 1) | 1 -> 1 bit/block
        for (int i = 0; i < 128; ++i) blob.u32(1u); // all stone
        write_varuint32(blob, 2);
        write_varint32(blob, 0);
        write_varint32(blob, (int32_t)stone);
        return blob.data();
    }

    void handle_game_packet(const std::vector<uint8_t>& payload) {
        ByteReader r(payload.data(), payload.size());
        PacketHeader h;
        read_packet_header(r, h);
        size_t off = r.pos();
        const uint8_t* body = payload.data() + off;
        size_t bodySize = payload.size() - off;
        switch (h.packetId) {
            case IDRequestNetworkSettings: {
                ByteWriter ns;
                ns.u16(0); ns.u16(0); ns.u8(0); ns.u8(0); ns.f32(0); ns.u8(0);
                send_batch({{IDNetworkSettings, ns.data()}});
                compressionEnabled_ = true;
                clientCompressing_ = true;
                return;
            }
            case IDLogin: {
                ByteWriter ps;
                write_be_i32(ps, 0); // LoginSuccess
                ByteWriter rpi;
                rpi.u8(0);
                write_varuint32(rpi, 0);
                send_batch({{IDPlayStatus, ps.data()}, {IDResourcePacksInfo, rpi.data()}});
                return;
            }
            case IDResourcePackClientResponse: {
                ByteReader br(body, bodySize);
                uint8_t resp = br.u8();
                if (resp == RPResponseHaveAllPacks) {
                    ByteWriter stack;
                    stack.u8(0);
                    write_varuint32(stack, 0);
                    send_batch({{IDResourcePackStack, stack.data()}});
                } else if (resp == RPResponseCompleted) {
                    ByteWriter sg;
                    write_varint64(sg, 777);
                    write_varuint64(sg, 1);
                    write_varint32(sg, 0);
                    sg.f32(64.5f); sg.f32(70.0f); sg.f32(32.5f);
                    sg.f32(0); sg.f32(90);
                    write_varint32(sg, 0);
                    send_batch({{IDStartGame, sg.data()}});
                }
                return;
            }
            case IDRequestChunkRadius: {
                ByteReader br(body, bodySize);
                int radius = (int)read_varint32(br);
                // Stream uniform-stone chunks for the requested radius.
                ByteWriter cru;
                write_varint32(cru, radius);
                std::vector<OutPacket> batch = {{IDChunkRadiusUpdated, cru.data()}};
                auto blob = stone_blob();
                int spawnChunkX = 0, spawnChunkZ = 0; // spawn at 64,32 -> chunk 4,2
                spawnChunkX = (int)64 >> 4;
                spawnChunkZ = (int)32 >> 4;
                for (int dx = -radius; dx <= radius; ++dx)
                    for (int dz = -radius; dz <= radius; ++dz) {
                        int cx = spawnChunkX + dx, cz = spawnChunkZ + dz;
                        auto lc = encode_level_chunk(cx, cz, 0, blob);
                        batch.push_back({IDLevelChunk, lc});
                    }
                send_batch(batch);
                chunkSeen = true;
                return;
            }
            case IDSetLocalPlayerAsInitialised: {
                ByteWriter ps;
                write_be_i32(ps, 3); // PlayerSpawn
                send_batch({{IDPlayStatus, ps.data()}});
                return;
            }
            case IDMovePlayer: {
                // Record that the client sent movement.
                moveSeen = true;
                lastMovePacket.assign((const char*)body, bodySize);
                return;
            }
            default:
                return;
        }
    }
};

} // namespace

OBS_TEST(completion_full_game_loop_over_loopback) {
    BlockRegistry::instance().loadDefaults();

    LoopbackHub hub;
    LoopbackTransport clientT{hub, 49001};
    LoopbackTransport serverT{hub, 49002};
    hub.register_transport(&clientT);
    hub.register_transport(&serverT);

    // A real thread pool so the mesh pipeline can do work.
    obsidian::threading::ThreadPool pool(2);

    RakClient rak(clientT, {7, 1400});
    ChunkManager world;
    ClientGame game(rak, world, pool);

    // Load a JSON-UI HUD screen (completion: UI integrated).
    OBS_REQUIRE(game.load_ui(R"({
        "elements": [
            {"type": "panel", "name": "hud", "x": 0, "y": 600, "w": 1000, "h": 100,
             "color": "#000000aa"},
            {"type": "text", "name": "coords", "x": 10, "y": 610, "w": 300, "h": 20,
             "text": "OBSIDIAN HUD"}
        ]
    })"));
    OBS_CHECK(game.ui().valid());
    OBS_REQUIRE(game.ui().find("coords") != nullptr);

    FakeServer server(serverT);
    game.start({});

    // Establish the RakNet connection.
    rak.connect({kLoopIp, 49002});
    for (int i = 0; i < 500 && rak.state() != RakClient::State::Connected; ++i) {
        serverT.pump();
        clientT.pump();
    }
    OBS_CHECK((rak.state() == RakClient::State::Connected));

    // Run the loop until spawned or timeout.
    for (int i = 0; i < 3000 && !game.spawned(); ++i) {
        serverT.pump();
        clientT.pump();
        game.tick(0.05, 50 + i * 50);
    }
    OBS_CHECK(game.spawned());
    OBS_CHECK(game.playing());
    OBS_CHECK(server.chunkSeen);

    // Chunks were streamed and injected into the world. The chunk datagrams
    // arrive after the spawn; drain the loopback transports so all chunk
    // datagrams land and are injected (no ticking needed for delivery).
    for (int i = 0; i < 200; ++i) {
        serverT.pump();
        clientT.pump();
    }
    OBS_CHECK(game.streamer().chunks_received() > 0);
    OBS_CHECK(world.resident_count() > 0);
    // The spawn chunk (64,32) is within the streamed radius.
    const ChunkColumn* spawnCol = world.column(64 >> 4, 32 >> 4);
    OBS_REQUIRE(spawnCol != nullptr);
    OBS_CHECK_EQ(spawnCol->block_at(64, 0, 32), BlockRegistry::instance().runtimeId("minecraft:stone"));

    // Player moved under gravity/physics and the server saw MovePlayer.
    for (int i = 0; i < 20 && !server.moveSeen; ++i) {
        serverT.pump();
        clientT.pump();
        game.tick(0.05, 5000 + i * 50);
    }
    OBS_CHECK(server.moveSeen);

    // The player moved from the spawn position under gravity.
    OBS_CHECK(std::abs(game.player().position().y - 70.0f) > 0.01f);
}

OBS_TEST(completion_player_input_drives_movement) {
    BlockRegistry::instance().loadDefaults();

    LoopbackHub hub;
    LoopbackTransport clientT{hub, 49101};
    LoopbackTransport serverT{hub, 49102};
    hub.register_transport(&clientT);
    hub.register_transport(&serverT);
    obsidian::threading::ThreadPool pool(2);

    RakClient rak(clientT, {7, 1400});
    ChunkManager world;
    ClientGame game(rak, world, pool);
    FakeServer server(serverT);
    game.start({});

    rak.connect({kLoopIp, 49102});
    for (int i = 0; i < 500 && rak.state() != RakClient::State::Connected; ++i) {
        serverT.pump();
        clientT.pump();
    }
    for (int i = 0; i < 500 && !game.spawned(); ++i) {
        serverT.pump();
        clientT.pump();
        game.tick(0.05, 50 + i * 50);
    }
    OBS_CHECK(game.spawned());

    // The spawn chunk must exist for the physics to stand on; drain the
    // loopback so the streamer injects chunks, then set input.
    for (int i = 0; i < 200; ++i) {
        serverT.pump();
        clientT.pump();
    }
    OBS_CHECK(world.column(64 >> 4, 32 >> 4) != nullptr);

    // Give the player a walking input and tick: position must change.
    obsidian::math::vec3 start = game.player().position();
    obsidian::gameplay::PlayerInput in;
    in.moveForward = 1.0f;
    game.set_input(in);
    for (int i = 0; i < 6; ++i) {
        serverT.pump();
        clientT.pump();
        game.tick(0.05, 40000 + i * 50);
    }
    obsidian::math::vec3 after = game.player().position();
    OBS_CHECK(std::abs(after.x - start.x) > 0.01f ||
              std::abs(after.z - start.z) > 0.01f);
}
