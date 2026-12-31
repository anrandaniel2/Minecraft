#include "net/Session.h"
#include "core/Log.h"
#include "core/Profiler.h"

#include <chrono>
#include <thread>

namespace obsidian::net {
namespace {
int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
} // namespace

bool Session::connect(const std::string& host, uint16_t port, const LoginIdentity& identity,
                      PacketHandler onPacket, DisconnectHandler onDisconnect, int timeoutMs) {
    identity_ = identity;
    identity_.serverAddress = host + ":" + std::to_string(port);
    serverAddress_ = identity_.serverAddress;
    onPacket_ = std::move(onPacket);
    onDisconnect_ = std::move(onDisconnect);
    connected_ = false;
    encryptionEnabled_ = false;
    packNegotiationDone_ = false;
    packsRequested_ = false;
    allPacksDownloadedSent_ = false;
    queuedPackets_.clear();
    offeredPacks_.clear(); pendingPacks_.clear(); packs_.clear();

    if (!rak_.connect(host, port, timeoutMs)) return false;
    auto deadline = nowMs() + timeoutMs;

    // Step 1: protocol negotiation
    RequestNetworkSettings settings;
    settings.clientProtocol = 2259;
    sendRawPacket(serializePacket(settings));
    std::vector<uint8_t> body;
    while (nowMs() < deadline) {
        if (waitForPacket(uint32_t(PacketId::IDNetworkSettings), body, 200)) {
            Reader nr(body); NetworkSettings ns; ns.decode(nr);
            codec_.compress = ns.compressionAlgorithm != 0xffff;
            codec_.compressionThreshold = ns.compressionThreshold;
            Log::info("NetworkSettings: compression threshold=" + std::to_string(ns.compressionThreshold) +
                      " algorithm=" + std::to_string(ns.compressionAlgorithm));
            break;
        }
        std::vector<uint8_t> raw;
        if (!rak_.poll(raw, 100)) continue;
        std::vector<std::vector<uint8_t>> pkts;
        std::string err;
        if (!codec_.decode(raw, pkts, &err)) { Log::warn("login batch: " + err); continue; }
        for (auto& p : pkts) {
            Reader r(p);
            uint32_t id = r.varu32();
            if (id == uint32_t(PacketId::IDNetworkSettings)) { body.assign(r.ptr(), r.ptr() + r.remaining()); break; }
            if (id == uint32_t(PacketId::IDPlayStatus)) {
                Log::warn("server skipped NetworkSettings");
                goto gotSettings;
            }
            if (id == uint32_t(PacketId::IDDisconnect)) {
                Disconnect d; d.decode(r);
                Log::error("disconnected during settings: " + d.message);
                rak_.disconnect(); return false;
            }
        }
    }
gotSettings:;

    // Step 2: Login with self-signed / authenticated chain
    crypto::EcKey key;
    if (!key.generateP384()) { Log::error("failed to generate P-384 identity key"); rak_.disconnect(); return false; }
    static int64_t randomId = [] {
        auto b = crypto::randomBytes(8); int64_t v = 0;
        for (int i = 0; i < 8; ++i) v = (v << 8) | b[i];
        return v & 0x7fffffffffffffffLL;
    }();
    std::string selfSignedId;
    auto requestBytes = makeLoginRequest(identity_, key, randomId, &selfSignedId);
    Log::info("Login as " + identity_.displayName + " (" + selfSignedId + ")");
    Login login;
    login.clientProtocol = 2259;
    login.connectionRequest = std::move(requestBytes);
    sendRawPacket(serializePacket(login));

    bool handshakeReceived = false;
    bool loggedIn = false;
    while (nowMs() < deadline) {
        std::vector<uint8_t> raw;
        if (!rak_.poll(raw, 200)) continue;
        std::vector<std::vector<uint8_t>> pkts;
        std::string err;
        if (!codec_.decode(raw, pkts, &err)) { Log::warn("login batch: " + err); continue; }
        for (auto& p : pkts) {
            Reader r(p);
            uint32_t id = r.varu32();
            if (id == uint32_t(PacketId::IDServerToClientHandshake)) {
                ServerToClientHandshake hs; hs.decode(r);
                uint8_t derived[32]; std::string e;
                if (!processServerHandshake(hs.jwt, key, derived, &e)) {
                    Log::error("encryption handshake failed: " + e);
                    rak_.disconnect(); return false;
                }
                codec_.enableEncryption(derived);
                encryptionEnabled_ = true;
                handshakeReceived = true;
                ClientToServerHandshake reply;
                sendRawPacket(serializePacket(reply));
                Log::info("Encryption enabled (ECDH P-384 + AES-256-CTR)");
            } else if (id == uint32_t(PacketId::IDPlayStatus)) {
                PlayStatus ps; ps.decode(r);
                if (ps.status == 0) { loggedIn = true; break; }
                Log::error("PlayStatus=" + std::to_string(ps.status) + " during login");
                rak_.disconnect(); return false;
            } else if (id == uint32_t(PacketId::IDDisconnect)) {
                Disconnect d; d.decode(r);
                Log::error("disconnected during login: " + d.message);
                rak_.disconnect(); return false;
            } else if (id == uint32_t(PacketId::IDResourcePacksInfo) ||
                       id == uint32_t(PacketId::IDStartGame) ||
                       id == uint32_t(PacketId::IDDimensionData) ||
                       id == uint32_t(PacketId::IDDisconnect)) {
                queuedPackets_.push_back(p);
                loggedIn = true; break;
            }
        }
        if (loggedIn) break;
    }
    if (!loggedIn) { Log::error("login timed out (handshake=" + std::to_string(handshakeReceived) + ")"); rak_.disconnect(); return false; }
    connected_ = true;
    Log::info("Bedrock session established");
    return true;
}

bool Session::waitForPacket(uint32_t id, std::vector<uint8_t>& body, int timeoutMs) {
    auto deadline = nowMs() + timeoutMs;
    while (nowMs() < deadline) {
        std::vector<uint8_t> raw;
        if (!rak_.poll(raw, 50)) continue;
        std::vector<std::vector<uint8_t>> pkts;
        if (!codec_.decode(raw, pkts)) continue;
        for (auto& p : pkts) {
            Reader r(p);
            uint32_t pid = r.varu32();
            if (pid == id) { body.assign(r.ptr(), r.ptr() + r.remaining()); return true; }
            if (pid == uint32_t(PacketId::IDDisconnect)) return false;
        }
    }
    return false;
}

void Session::send(const Packet& packet) {
    sendRawPacket(serializePacket(packet));
}
void Session::sendRawPacket(const std::vector<uint8_t>& packetBytes) {
    if (!rak_.connected()) return;
    std::vector<std::vector<uint8_t>> batch = {packetBytes};
    rak_.send(codec_.encode(batch));
}

bool Session::poll(int timeoutMs) {
    if (!connected_) return false;
    if (!queuedPackets_.empty()) {
        auto p = std::move(queuedPackets_.front());
        queuedPackets_.pop_front();
        if (!handlePacket(p)) { connected_ = false; return false; }
        return true;
    }
    std::vector<uint8_t> raw;
    if (!rak_.poll(raw, timeoutMs)) return rak_.connected();
    ScopedTimer t("Session::poll");
    std::vector<std::vector<uint8_t>> pkts;
    std::string err;
    if (!codec_.decode(raw, pkts, &err)) {
        Log::warn("batch decode: " + err);
        return true;
    }
    for (auto& p : pkts) {
        if (!handlePacket(p)) { connected_ = false; return false; }
    }
    return true;
}

bool Session::handlePacket(const std::vector<uint8_t>& bytes) {
    Reader r(bytes);
    uint32_t id = r.varu32();
    std::vector<uint8_t> body(r.ptr(), r.ptr() + r.remaining());
    auto pk = deserializePacket(id, body);
    if (!pk) return true; // ignored or malformed (already logged)

    // Resource pack negotiation state machine
    if (auto* p = dynamic_cast<ResourcePacksInfo*>(pk.get())) { handleResourcePacks(*p); return true; }
    if (auto* p = dynamic_cast<ResourcePackStack*>(pk.get())) { handleResourcePackStack(*p); return true; }
    if (auto* p = dynamic_cast<ResourcePackDataInfo*>(pk.get())) { handlePackDataInfo(*p); return true; }
    if (auto* p = dynamic_cast<ResourcePackChunkData*>(pk.get())) { handlePackChunkData(*p); return true; }
    if (auto* p = dynamic_cast<Disconnect*>(pk.get())) {
        connected_ = false;
        if (onDisconnect_) onDisconnect_(p->message);
        return false;
    }
    if (onPacket_) onPacket_(*pk);
    return true;
}

namespace {
// Vanilla parses pack versions into major.minor.patch before comparing them.
std::string canonicalVersion(const std::string& v) {
    int parts[3] = {0, 0, 0};
    size_t pos = 0;
    for (int i = 0; i < 3; ++i) {
        if (pos >= v.size() || v[pos] < '0' || v[pos] > '9') return v;
        long val = 0;
        while (pos < v.size() && v[pos] >= '0' && v[pos] <= '9') {
            val = val * 10 + (v[pos++] - '0');
            if (val > 1000000) return v;
        }
        parts[i] = int(val);
        if (i < 2) {
            if (pos >= v.size() || v[pos] != '.') return v;
            ++pos;
        }
    }
    if (pos != v.size()) return v;
    return std::to_string(parts[0]) + "." + std::to_string(parts[1]) + "." + std::to_string(parts[2]);
}
} // namespace

void Session::handleResourcePacks(const ResourcePacksInfo& pk) {
    offeredPacks_ = pk.packs;
    ClientCacheStatus cache; cache.enabled = false; send(cache);
    std::vector<std::string> downloadIds;
    for (const auto& p : pk.packs) {
        if (p.uuid.empty()) continue;
        std::string id = p.uuid + "_" + canonicalVersion(p.version);
        if (pendingPacks_.count(id)) continue;
        PendingPack pending;
        pending.pack.uuid = p.uuid;
        pending.pack.version = p.version;
        pending.pack.name = p.name;
        pendingPacks_[id] = std::move(pending);
        downloadIds.push_back(id);
    }
    if (downloadIds.empty()) {
        ResourcePackClientResponse resp;
        resp.response = 2; // all packs downloaded -> expect ResourcePackStack
        send(resp);
        allPacksDownloadedSent_ = true;
        return;
    }
    ResourcePackClientResponse resp;
    resp.response = 1; // send packs
    resp.packsToDownload = std::move(downloadIds);
    send(resp);
    packsRequested_ = true;
    Log::info("Requesting " + std::to_string(resp.packsToDownload.size()) + " server resource packs");
}
void Session::handleResourcePackStack(const ResourcePackStack& pk) {
    (void)pk;
    ResourcePackClientResponse resp;
    resp.response = 3; // resourcepackstackfinished
    send(resp);
    packNegotiationDone_ = true;
}
void Session::handlePackDataInfo(const ResourcePackDataInfo& pk) {
    auto it = pendingPacks_.find(pk.uuid);
    if (it == pendingPacks_.end()) return;
    auto& d = it->second;
    if (d.infoReceived) return;
    d.infoReceived = true;
    d.chunkCount = pk.chunkCount;
    d.pack.data.resize(size_t(pk.size));
    // Request all chunks in bounded batches.
    for (uint32_t i = 0; i < pk.chunkCount; ++i) {
        ResourcePackChunkRequest req; req.uuid = pk.uuid; req.chunkIndex = int32_t(i);
        send(req);
    }
}
void Session::handlePackChunkData(const ResourcePackChunkData& pk) {
    auto it = pendingPacks_.find(pk.uuid);
    if (it == pendingPacks_.end()) return;
    auto& d = it->second;
    if (pk.dataOffset + pk.data.size() > d.pack.data.size()) return;
    std::memcpy(d.pack.data.data() + pk.dataOffset, pk.data.data(), pk.data.size());
    if (!d.chunksReceived.insert(pk.chunkIndex).second) return;
    if (d.finished || d.chunksReceived.size() < d.chunkCount) return;
    d.finished = true;
    packs_.push_back(std::move(d.pack));
    Log::info("Downloaded resource pack " + pk.uuid + " (" + std::to_string(packs_.size()) + " total)");
    if (allPacksDownloadedSent_ || !packsRequested_) return;
    for (const auto& [id, p] : pendingPacks_) if (!p.finished) return;
    ResourcePackClientResponse resp;
    resp.response = 2; // downloadingfinished
    send(resp);
    allPacksDownloadedSent_ = true;
}

void Session::disconnect() {
    connected_ = false;
    rak_.disconnect();
}

} // namespace obsidian::net
