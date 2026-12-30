#include "engine/core/test/test.h"
#include "gameplay/entities/entity.h"
#include "networking/bedrock/bedrock_session.h"
#include "networking/bedrock/entity_sync.h"
#include "networking/raknet/raknet_client.h"
#include "engine/core/encoding/inflate.h"

#include <cstdio>
#include <deque>
#include <functional>
#include <vector>

using namespace obsidian::net;
using namespace obsidian::net::raknet;
using namespace obsidian::net::bedrock;
using obsidian::encoding::ByteWriter;
using obsidian::encoding::zlib_compress;
using obsidian::encoding::zlib_decompress;

// =============================================================================
// Loopback RakNet pair (same harness as the RakNet tests, distilled).
// =============================================================================
namespace {

constexpr uint32_t kLoopIp = 0x7F000001u;

class LoopbackTransport;

class LoopbackHub {
public:
    void route(std::vector<uint8_t> data, const Endpoint& to, const Endpoint& from);
    void register_transport(LoopbackTransport* t) { transports_.push_back(t); }
    std::vector<LoopbackTransport*> transports_;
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
        auto [itemData, itemFrom] = std::move(inbox_.front());
        inbox_.pop_front();
        if (recv_) recv_(itemData.data(), itemData.size(), itemFrom);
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
    for (auto* t : transports_) {
        if (t->local_ == to) {
            t->inbox_.push_back({std::move(data), from});
            return;
        }
    }
}

// Pump both transports until the predicate holds (bounded).
template <typename Fn>
void pump_until(LoopbackTransport& clientT, LoopbackTransport& serverT, Fn pred) {
    for (int i = 0; i < 5000 && !pred(); ++i) {
        serverT.pump();
        clientT.pump();
    }
}

} // namespace

OBS_TEST(bedrock_frame_codec_roundtrip) {
    // Batch of three payloads, uncompressed -> compressed -> decompressed.
    std::vector<std::vector<uint8_t>> payloads = {{1, 2, 3}, {4, 5}, {}};
    CompressionState off;
    auto raw = encode_frame(payloads, off);
    std::vector<std::vector<uint8_t>> out;
    OBS_CHECK(decode_frame(raw.data(), raw.size(), off, out));
    OBS_CHECK_EQ(out.size(), 3u);
    OBS_CHECK((out[0] == std::vector<uint8_t>{1, 2, 3}));

    // Compressed path with threshold 0 (always compress).
    CompressionState zlib;
    zlib.enabled = true;
    zlib.threshold = 0;
    auto framed = encode_frame(payloads, zlib);
    OBS_CHECK_EQ(framed[0], 0x00); // zlib flag
    out.clear();
    OBS_CHECK(decode_frame(framed.data(), framed.size(), zlib, out));
    OBS_CHECK_EQ(out.size(), 3u);
    OBS_CHECK((out[1] == std::vector<uint8_t>{4, 5}));

    // Below-threshold batch stays raw (flag 0x01).
    CompressionState thr;
    thr.enabled = true;
    thr.threshold = 4096;
    auto rawFramed = encode_frame(payloads, thr);
    OBS_CHECK_EQ(rawFramed[0], 0x01);
    out.clear();
    OBS_CHECK(decode_frame(rawFramed.data(), rawFramed.size(), thr, out));
    OBS_CHECK_EQ(out.size(), 3u);

    // zlib stored-block compressor round-trips real data and python-style
    // streams verify via our own decompressor.
    std::vector<uint8_t> big(200000);
    for (size_t i = 0; i < big.size(); ++i) big[i] = (uint8_t)(i * 131 & 0xFF);
    std::vector<uint8_t> compressed;
    OBS_CHECK(zlib_compress(big.data(), big.size(), compressed));
    std::vector<uint8_t> restored;
    OBS_CHECK(zlib_decompress(compressed.data(), compressed.size(), restored));
    OBS_CHECK(restored == big);
}

// =============================================================================
// FakeBedrockServer: drives the login flow over the loopback RakNet pair.
// =============================================================================
namespace {

class FakeBedrockServer {
public:
    FakeBedrockServer(LoopbackTransport& t) : t_(t) {
        t_.set_recv([this](const uint8_t* d, size_t n, const Endpoint& from) {
            clientAddr_ = from;
            handle(d, n);
        });
    }

    // Encode and send one game packet to the client (server -> client).
    void send_game_packet(uint32_t id, const std::vector<uint8_t>& payload) {
        send_batch({{id, payload}});
    }

    std::vector<uint8_t> make_add_actor(int64_t uid, uint64_t rid, const std::string& type,
                                        float x, float y, float z) {
        ByteWriter p;
        write_varint64(p, uid);
        write_varuint64(p, rid);
        p.string(type);
        p.f32(x); p.f32(y); p.f32(z);
        p.f32(0); p.f32(0); p.f32(0); // velocity
        p.f32(0); p.f32(90); p.f32(90); p.f32(90); // pitch/yaw/head/body
        return p.data();
    }

    std::vector<uint8_t> make_move_player(uint64_t rid, float x, float y, float z,
                                          float yaw, bool onGround) {
        ByteWriter p;
        write_varuint64(p, rid);
        p.f32(x); p.f32(y); p.f32(z);
        p.f32(0); p.f32(yaw); p.f32(yaw); // pitch/yaw/headYaw
        p.u8(0); // mode normal
        p.u8(onGround ? 1 : 0);
        write_varuint64(p, 0); // ridden id
        p.u8(0); // no teleport data
        write_varuint64(p, 123); // tick
        return p.data();
    }

    std::vector<uint8_t> make_remove_actor(int64_t uid) {
        ByteWriter p;
        write_varint64(p, uid);
        return p.data();
    }

    std::vector<uint8_t> make_set_actor_motion(uint64_t rid, float vx, float vy, float vz) {
        ByteWriter p;
        write_varuint64(p, rid);
        p.f32(vx); p.f32(vy); p.f32(vz);
        write_varuint64(p, 123);
        return p.data();
    }

    std::function<void(const std::vector<uint8_t>&)> onChatFromClient;
    bool loginSeen = false;
    bool spawnAckSeen = false;
    bool entitySpawned = false;
    bool entityDespawned = false;
    std::string entityType;
    uint64_t entityRuntimeId = 0;
    int64_t entityUniqueId = 0;
    bool gotChat = false;
    std::string lastChat;

private:
    LoopbackTransport& t_;
    Endpoint clientAddr_{};
    CompressionState compression_;
    uint32_t datagramSeq_ = 0;
    uint32_t messageIndex_ = 0;
    uint32_t orderIndex_ = 0;
    uint64_t now_ = 0;

    struct OutPacket { uint32_t id; std::vector<uint8_t> payload; };

    void send_batch(const std::vector<OutPacket>& packets) {
        std::vector<std::vector<uint8_t>> bodies;
        for (auto& p : packets) {
            ByteWriter body;
            write_packet_header(body, p.id);
            body.bytes(p.payload.data(), p.payload.size());
            bodies.push_back(body.data());
        }
        CompressionState cs;
        cs.enabled = compressionEnabled_;
        cs.threshold = 0;
        cs.algorithm = 0;
        auto frame = encode_frame(bodies, cs);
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

    bool compressionEnabled_ = false;

    // Send one raw RakNet frame (RakNet-internal messages).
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

    void handle(const uint8_t* data, size_t size) {
        uint8_t id = data[0];
        if ((id & (kFlagACK | kFlagNACK)) != 0) return;
        if ((id & kFlagDatagram) != 0) {
            ByteReader seqReader(data + 1, size - 1);
            uint32_t seq = read_u24(seqReader);
            ByteWriter ack;
            write_ack_records(ack, false, {seq});
            t_.send_to(ack.data().data(), ack.size(), clientAddr_);
            uint32_t s2;
            std::vector<Frame> frames;
            parse_datagram_frames(data + 1, size - 1, s2, frames);
            // The client mirrors compressionEnabled_ once it enables it.
            CompressionState cs;
            cs.enabled = clientCompressing_;
            for (auto& f : frames) {
                // RakNet-internal messages ride as frames before any Bedrock
                // batch; consume them at the RakNet layer.
                if (!f.payload.empty() && f.payload[0] == IDConnectionRequest) {
                    ByteWriter w;
                    { uint8_t ip[4] = {(uint8_t)(clientAddr_.ip >> 24), (uint8_t)(clientAddr_.ip >> 16),
                                       (uint8_t)(clientAddr_.ip >> 8), (uint8_t)clientAddr_.ip};
                      write_connection_request_accepted(w, ip, clientAddr_.port, now_, now_ + 1); }
                    send_frame_direct(w.data(), Reliable);
                    continue;
                }
                if (!f.payload.empty() && f.payload[0] == IDNewIncomingConnection) {
                    continue; // handshake complete
                }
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
                decode_frame(f.payload.data(), f.payload.size(), cs, payloads);
                for (auto& p : payloads) handle_game_packet(p);
            }
            return;
        }
        // Offline RakNet handshake (same as FakeServer in the RakNet tests).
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

    void handle_game_packet(const std::vector<uint8_t>& payload) {
        ByteReader r(payload.data(), payload.size());
        PacketHeader h;
        read_packet_header(r, h);
        size_t off = r.pos();
        const uint8_t* body = payload.data() + off;
        size_t bodySize = payload.size() - off;
        switch (h.packetId) {
            case IDRequestNetworkSettings: {
                ByteReader br(body, bodySize);
                int32_t proto = read_be_i32(br);
                loginSeen = proto == kBedrockProtocolVersion;
                // NetworkSettings enabling zlib compression.
                ByteWriter ns;
                ns.u16(0);    // threshold: always compress
                ns.u16(0);    // algorithm: zlib
                ns.u8(0);     // throttle
                ns.u8(0);
                ns.f32(0);
                ns.u8(0);
                send_batch({{IDNetworkSettings, ns.data()}});
                compressionEnabled_ = true;
                clientCompressing_ = true;
                return;
            }
            case IDLogin: {
                ByteReader br(body, bodySize);
                int32_t proto = read_be_i32(br);
                loginSeen = loginSeen && proto == kBedrockProtocolVersion;
                // PlayStatus LoginSuccess + resource packs info.
                ByteWriter ps;
                write_be_i32(ps, 0); // LoginSuccess
                ByteWriter rpi;
                rpi.u8(0); // forcePacks = false
                write_varuint32(rpi, 0); // no packs
                send_batch({{IDPlayStatus, ps.data()}, {IDResourcePacksInfo, rpi.data()}});
                return;
            }
            case IDResourcePackClientResponse: {
                ByteReader br(body, bodySize);
                uint8_t response = br.u8();
                if (response == RPResponseHaveAllPacks) {
                    // ResourcePackStack (minimal).
                    ByteWriter stack;
                    stack.u8(0); // resourcePackRequired = false
                    write_varuint32(stack, 0); // no packs
                    send_batch({{IDResourcePackStack, stack.data()}});
                } else if (response == RPResponseCompleted) {
                    // StartGame (prefix fields) + chunk radius.
                    ByteWriter sg;
                    write_varint64(sg, 12345);       // entityUniqueId
                    write_varuint64(sg, 1);          // entityRuntimeId
                    write_varint32(sg, 0);           // gamemode survival
                    sg.f32(64.5f); sg.f32(70.0f); sg.f32(32.5f); // position
                    sg.f32(0); sg.f32(90);           // pitch/yaw
                    write_varint32(sg, 0);           // dimension overworld
                    ByteWriter radius;
                    write_varint32(radius, 8);       // chunk radius request
                    send_batch({{IDStartGame, sg.data()}, {IDRequestChunkRadius, radius.data()}});
                }
                return;
            }
            case IDRequestChunkRadius: {
                ByteWriter cru;
                write_varint32(cru, 8);
                ByteWriter slpi;
                slpi.u8(4);
                write_varuint64(slpi, 1);
                send_batch({{IDChunkRadiusUpdated, cru.data()},
                            {IDSetLocalPlayerAsInitialised, slpi.data()}});
                return;
            }
            case IDSetLocalPlayerAsInitialised: {
                spawnAckSeen = true;
                // PlayStatus PlayerSpawn completes the client's spawn flow.
                ByteWriter ps;
                write_be_i32(ps, 3);
                send_batch({{IDPlayStatus, ps.data()}});
                return;
            }
            case IDAddActor: {
                ByteReader br(body, bodySize);
                AddActorInfo a;
                if (parse_add_actor(body, bodySize, a)) {
                    entitySpawned = true;
                    entityType = a.entityType;
                    entityRuntimeId = a.entityRuntimeId;
                }
                return;
            }
            case IDRemoveActor: {
                ByteReader br(body, bodySize);
                RemoveActorInfo rm;
                if (parse_remove_actor(body, bodySize, rm)) {
                    entityDespawned = true;
                    entityUniqueId = rm.entityUniqueId;
                }
                return;
            }
            case IDText: {
                TextPayload text;
                if (parse_text(body, bodySize, text)) {
                    gotChat = true;
                    lastChat = text.message;
                    if (onChatFromClient) onChatFromClient({});
                    // Echo it back as a chat message from another player.
                    ByteWriter echo;
                    write_text_chat(echo, "Steve", text.message);
                    send_batch({{IDText, echo.data()}});
                }
                return;
            }
            default:
                return;
        }
    }

public:
    bool clientCompressing_ = false;
};

} // namespace

OBS_TEST(bedrock_full_login_flow_over_loopback) {
    LoopbackHub hub;
    LoopbackTransport clientT{hub, 48001};
    LoopbackTransport serverT{hub, 48002};
    hub.register_transport(&clientT);
    hub.register_transport(&serverT);
    RakClient rak(clientT, {7, 1400});
    FakeBedrockServer server(serverT);
    BedrockSession session(rak);

    bool sawStartGame = false, spawned = false;
    BedrockSession::GameInfo info;
    session.onStartGame = [&](const BedrockSession::GameInfo& gi) {
        sawStartGame = true;
        info = gi;
    };
    session.onPlayStatus = [&](int32_t status) {
        if (status == 3) spawned = true; // PlayerSpawn
    };
    session.complete_spawn();

    // Establish the RakNet connection first, then run the login flow.
    rak.connect({kLoopIp, 48002});
    for (int i = 0; i < 500 && rak.state() != RakClient::State::Connected; ++i) {
        serverT.pump();
        clientT.pump();
    }
    OBS_CHECK(rak.state() == RakClient::State::Connected);

    // Minimal connection request blob (auth JWT integration lands later).
    std::vector<uint8_t> connReq;
    const char* blob = R"({"chain":[],"identityPublicKey":"x"})";
    connReq.assign(blob, blob + strlen(blob));
    session.login(connReq);

    // Pump the entire flow; the client acks the spawn once world loading
    // completes (StartGame received).
    for (int i = 0; i < 2000 &&
         !(session.state() == BedrockSession::State::Playing && server.spawnAckSeen);
         ++i) {
        serverT.pump();
        clientT.pump();
        session.tick(10 + i * 10);
        if (session.state() == BedrockSession::State::SpawnPending)
            session.complete_spawn();
    }
    OBS_CHECK(server.loginSeen);
    OBS_CHECK(sawStartGame);
    OBS_CHECK_EQ((int)session.state(), (int)BedrockSession::State::Playing);
    OBS_CHECK(spawned);
    OBS_CHECK_EQ(info.entityUniqueId, 12345);
    OBS_CHECK_EQ(info.entityRuntimeId, 1u);
    OBS_CHECK_LT(std::abs(info.x - 64.5f), 0.01f);
    OBS_CHECK_LT(std::abs(info.y - 70.0f), 0.01f);
    OBS_CHECK_LT(std::abs(info.yaw - 90.0f), 0.01f);
    OBS_CHECK_EQ(info.dimension, 0);
    OBS_CHECK_EQ(info.playerGameMode, 0);
}

OBS_TEST(bedrock_chat_roundtrip_after_login) {
    LoopbackHub hub;
    LoopbackTransport clientT{hub, 48101};
    LoopbackTransport serverT{hub, 48102};
    hub.register_transport(&clientT);
    hub.register_transport(&serverT);
    RakClient rak(clientT, {7, 1400});
    FakeBedrockServer server(serverT);
    BedrockSession session(rak);

    std::string echoed;
    server.onChatFromClient = [&](const std::vector<uint8_t>&) {};
    session.onText = [&](const TextPayload& t) { echoed = t.message; };

    rak.connect({kLoopIp, 48102});
    for (int i = 0; i < 500 && rak.state() != RakClient::State::Connected; ++i) {
        serverT.pump();
        clientT.pump();
    }
    OBS_CHECK(rak.state() == RakClient::State::Connected);
    const char* blob = "{}";
    std::vector<uint8_t> connReq(blob, blob + strlen(blob));
    session.login(connReq);
    for (int i = 0; i < 2000 && session.state() != BedrockSession::State::Playing; ++i) {
        serverT.pump();
        clientT.pump();
        session.tick(10 + i * 10);
        if (session.state() == BedrockSession::State::SpawnPending)
            session.complete_spawn();
    }
    OBS_CHECK_EQ((int)session.state(), (int)BedrockSession::State::Playing);

    // Client sends chat; server echoes it back as a chat Text packet.
    session.send_chat("Hello from OBSIDIAN");
    for (int i = 0; i < 500 && echoed.empty(); ++i) {
        serverT.pump();
        clientT.pump();
    }
    OBS_CHECK(server.gotChat);
    OBS_CHECK_EQ(echoed, std::string("Hello from OBSIDIAN"));
}

OBS_TEST(bedrock_entity_sync_over_loopback) {
    LoopbackHub hub;
    LoopbackTransport clientT{hub, 48201};
    LoopbackTransport serverT{hub, 48202};
    hub.register_transport(&clientT);
    hub.register_transport(&serverT);
    RakClient rak(clientT, {7, 1400});
    FakeBedrockServer server(serverT);
    BedrockSession session(rak);
    obsidian::gameplay::EntityStore store;
    obsidian::net::bedrock::EntitySync sync(session, store);
    sync.update(1000);

    // Establish the RakNet connection first, then run the login flow.
    rak.connect({kLoopIp, 48202});
    for (int i = 0; i < 500 && rak.state() != RakClient::State::Connected; ++i) {
        serverT.pump();
        clientT.pump();
    }
    session.login({});
    // Run the login flow to Playing state.
    for (int i = 0; i < 2000 && session.state() != BedrockSession::State::Playing; ++i) {
        serverT.pump();
        clientT.pump();
        session.tick(10 + i * 10);
        if (session.state() == BedrockSession::State::SpawnPending) session.complete_spawn();
    }
    sync.update(5000);
    OBS_CHECK_EQ((int)session.state(), (int)BedrockSession::State::Playing);
    OBS_CHECK_EQ(store.count(), 0u);

    // Server spawns a skeleton.
    server.send_game_packet(IDAddActor,
                            server.make_add_actor(5001, 9001, "minecraft:skeleton", 10, 20, 30));
    pump_until(clientT, serverT, [&] { return store.count() == 1; });
    const obsidian::gameplay::Entity* sk = store.get(9001);
    OBS_REQUIRE(sk != nullptr);
    OBS_CHECK_EQ(sk->type, std::string("minecraft:skeleton"));
    OBS_CHECK_EQ(sk->uniqueId, 5001);
    OBS_CHECK_EQ(sk->isPlayer, false);
    OBS_CHECK_LT(std::abs(sk->position.x - 10.f), 0.001f);

    // Server moves it.
    sync.update(2000);
    server.send_game_packet(IDMovePlayer,
                            server.make_move_player(9001, 20, 20, 30, 180, true));
    pump_until(clientT, serverT, [&] {
        const obsidian::gameplay::Entity* e = store.get(9001);
        return e && std::abs(e->position.x - 20.f) < 0.001f;
    });
    sync.update(3000);
    const obsidian::gameplay::Entity* moved = store.get(9001);
    OBS_REQUIRE(moved != nullptr);
    OBS_CHECK_LT(std::abs(moved->position.x - 20.f), 0.001f);
    OBS_CHECK_EQ(moved->yaw > 179.f, true);
    OBS_CHECK_EQ(moved->onGround, true);

    // Server applies velocity.
    server.send_game_packet(IDSetActorMotion, server.make_set_actor_motion(9001, 1.0f, 0.0f, 0.0f));
    pump_until(clientT, serverT, [&] {
        const obsidian::gameplay::Entity* e = store.get(9001);
        return e && std::abs(e->velocity.x - 1.0f) < 0.001f;
    });

    // Server despawns it.
    server.send_game_packet(IDRemoveActor, server.make_remove_actor(5001));
    pump_until(clientT, serverT, [&] { return store.count() == 0; });
    OBS_CHECK_EQ(store.count(), 0u);
}
