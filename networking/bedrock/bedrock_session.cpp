// OBSIDIAN - Bedrock client session implementation.
#include "networking/bedrock/bedrock_session.h"
#include "engine/core/encoding/inflate.h"

#include <cstring>

namespace obsidian::net::bedrock {

using obsidian::encoding::ByteReader;
using obsidian::encoding::ByteWriter;
using obsidian::encoding::zlib_compress;
using obsidian::encoding::zlib_decompress;

// --- Frame codec -------------------------------------------------------------

std::vector<uint8_t> encode_frame(const std::vector<std::vector<uint8_t>>& payloads,
                                  const CompressionState& compression) {
    // Batch: [Varuint32 length][payload] repeated.
    ByteWriter batch;
    for (const auto& p : payloads) {
        write_varuint32(batch, (uint32_t)p.size());
        batch.bytes(p.data(), p.size());
    }
    if (!compression.enabled) return batch.data();
    // Compressed framing: 0x00 + zlib batch, or 0x01 + raw batch when below
    // the compression threshold (or the algorithm is 'none').
    if (compression.algorithm == 0xffff || batch.size() < compression.threshold) {
        std::vector<uint8_t> out;
        out.push_back(0x01);
        out.insert(out.end(), batch.data().begin(), batch.data().end());
        return out;
    }
    std::vector<uint8_t> compressed;
    zlib_compress(batch.data().data(), batch.size(), compressed);
    std::vector<uint8_t> out;
    out.push_back(0x00);
    out.insert(out.end(), compressed.begin(), compressed.end());
    return out;
}

bool decode_frame(const uint8_t* data, size_t size, const CompressionState& compression,
                  std::vector<std::vector<uint8_t>>& out) {
    const uint8_t* body = data;
    size_t bodySize = size;
    std::vector<uint8_t> inflated;
    if (compression.enabled && bodySize > 0) {
        uint8_t flag = body[0];
        if (flag == 0x00) {
            if (!zlib_decompress(body + 1, bodySize - 1, inflated)) return false;
            body = inflated.data();
            bodySize = inflated.size();
        } else if (flag == 0x01) {
            ++body;
            --bodySize;
        } else {
            return false; // unknown compression header
        }
    }
    ByteReader r(body, bodySize);
    while (r.has(1)) {
        uint32_t len = read_varuint32(r);
        if (!r.has(len)) return false;
        std::vector<uint8_t> payload(len);
        r.read(payload.data(), len);
        out.push_back(std::move(payload));
    }
    return true;
}

// --- Session -----------------------------------------------------------------

BedrockSession::BedrockSession(raknet::RakClient& rak) : rak_(rak) {
    rak_.onPacket = [this](const uint8_t* d, size_t n) { handle_raknet_payload(d, n); };
    rak_.onDisconnected = [this](const std::string& reason) {
        state_ = State::Closed;
        if (onDisconnected) onDisconnected(reason);
    };
}

void BedrockSession::send(uint32_t packetId, const std::vector<uint8_t>& payload) {
    ByteWriter w;
    write_packet_header(w, packetId);
    w.bytes(payload.data(), payload.size());
    std::vector<uint8_t> body{w.data().begin(), w.data().end()};
    std::vector<uint8_t> frame = encode_frame({body}, compression_);
    rak_.send(frame);
}

void BedrockSession::send_chat(const std::string& message) {
    ByteWriter p;
    write_text_chat(p, "", message);
    send(IDText, p.data());
}

void BedrockSession::login(const std::vector<uint8_t>& connectionRequest) {
    login_blob_ = connectionRequest;
    send_login_sequence();
    state_ = State::LoginSent;
}

void BedrockSession::set_deferred_login(const std::vector<uint8_t>& connectionRequest) {
    login_deferred_ = true;
    login_blob_ = connectionRequest;
}

void BedrockSession::send_deferred_login() {
    if (!login_deferred_) return;
    login_deferred_ = false;
    login(login_blob_);
}

void BedrockSession::send_login_sequence() {
    // RequestNetworkSettings first; the NetworkSettings reply handler sends
    // the actual Login packet once compression is negotiated.
    ByteWriter rns;
    write_request_network_settings(rns, kBedrockProtocolVersion);
    send(IDRequestNetworkSettings, rns.data());
}

void BedrockSession::disconnect(const std::string& reason) {
    lastDisconnect_ = reason;
    state_ = State::Closed;
    rak_.disconnect(reason);
}

void BedrockSession::handle_raknet_payload(const uint8_t* data, size_t size) {
    std::vector<std::vector<uint8_t>> payloads;
    if (!decode_frame(data, size, compression_, payloads)) return;
    for (auto& p : payloads) handle_game_packet(p);
}

void BedrockSession::handle_game_packet(const std::vector<uint8_t>& payload) {
    ByteReader r(payload.data(), payload.size());
    PacketHeader header;
    if (!read_packet_header(r, header)) return;
    size_t bodyOff = r.pos();
    handle_game_packet_body(header.packetId, payload.data() + bodyOff,
                            payload.size() - bodyOff);
}

void BedrockSession::handle_game_packet_body(uint32_t id, const uint8_t* data, size_t size) {
    switch (id) {
        case IDNetworkSettings: {
            NetworkSettingsPayload ns;
            if (!parse_network_settings(data, size, ns)) return;
            compression_.enabled = true;
            compression_.threshold = ns.compressionThreshold;
            compression_.algorithm = ns.compressionAlgorithm;
            // Login follows once compression is negotiated.
            ByteWriter p;
            write_login(p, kBedrockProtocolVersion, login_blob_);
            send(IDLogin, p.data());
            return;
        }
        case IDPlayStatus: {
            PlayStatusPayload ps;
            if (!parse_play_status(data, size, ps)) return;
            if (ps.status == 0 /*LoginSuccess*/) state_ = State::PacksPending;
            if (ps.status == 3 /*PlayerSpawn*/ && state_ == State::SpawnPending) {
                state_ = State::Playing;
            }
            if (onPlayStatus) onPlayStatus(ps.status);
            return;
        }
        case IDResourcePacksInfo: {
            // We accept all packs implicitly (vanilla pack support lands with
            // Milestone 8); answer that we have everything.
            ByteWriter resp;
            write_resource_pack_client_response(resp, RPResponseHaveAllPacks);
            send(IDResourcePackClientResponse, resp.data());
            return;
        }
        case IDResourcePackStack: {
            ByteWriter resp;
            write_resource_pack_client_response(resp, RPResponseCompleted);
            send(IDResourcePackClientResponse, resp.data());
            return;
        }
        case IDStartGame: {
            StartGameInfo info;
            if (!parse_start_game_prefix(data, size, info)) return;
            game_.entityUniqueId = info.entityUniqueId;
            game_.entityRuntimeId = info.entityRuntimeId;
            game_.playerGameMode = info.playerGameMode;
            game_.x = info.playerX;
            game_.y = info.playerY;
            game_.z = info.playerZ;
            game_.pitch = info.pitch;
            game_.yaw = info.yaw;
            game_.dimension = info.dimension;
            state_ = State::SpawnPending;
            if (onStartGame) onStartGame(game_);
            return;
        }
        case IDSetLocalPlayerAsInitialised: {
            SetLocalPlayerInitialised slpi;
            if (!parse_set_local_player_initialised(data, size, slpi)) return;
            runtimeId_ = slpi.runtimeId;
            // Client acknowledges once world load completes (complete_spawn()).
            return;
        }
        case IDText: {
            TextPayload text;
            if (!parse_text(data, size, text)) return;
            if (onText) onText(text);
            return;
        }
        default:
            if (onUnknownPacket) onUnknownPacket(id, data, size);
            return;
    }
}

void BedrockSession::complete_spawn() {
    if (state_ != State::SpawnPending) return;
    ByteWriter p;
    p.u8(4); // action: initialised
    write_varuint64(p, runtimeId_ ? runtimeId_ : (uint64_t)game_.entityRuntimeId);
    send(IDSetLocalPlayerAsInitialised, p.data());
}

void BedrockSession::tick(uint64_t) {}

} // namespace obsidian::net::bedrock
