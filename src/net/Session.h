#pragma once
#include "net/RakNet.h"
#include "net/BatchCodec.h"
#include "net/Jwt.h"
#include "net/Packets.h"
#include "core/Crypto.h"

#include <deque>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include <map>

namespace obsidian::net {

struct DownloadedResourcePack {
    std::string uuid;
    std::string version;
    std::string name;
    std::vector<uint8_t> data; // ZIP archive bytes
};

class Session {
public:
    using PacketHandler = std::function<void(const Packet&)>;
    using DisconnectHandler = std::function<void(const std::string&)>;

    bool connect(const std::string& host, uint16_t port, const LoginIdentity& identity,
                 PacketHandler onPacket, DisconnectHandler onDisconnect, int timeoutMs = 15000);
    void send(const Packet& packet);
    void sendRawPacket(const std::vector<uint8_t>& packetBytes);
    // Processes incoming batches for up to timeoutMs; returns false if disconnected.
    bool poll(int timeoutMs = 0);
    void disconnect();
    bool connected() const { return connected_ && rak_.connected(); }
    const std::vector<DownloadedResourcePack>& resourcePacks() const { return packs_; }
    const LoginIdentity& identity() const { return identity_; }
    int rttMs() const { return rak_.rttMs(); }
    const std::string& serverAddress() const { return serverAddress_; }

private:
    bool waitForPacket(uint32_t id, std::vector<uint8_t>& body, int timeoutMs);
    bool handlePacket(const std::vector<uint8_t>& bytes);
    void handleResourcePacks(const ResourcePacksInfo& pk);
    void handleResourcePackStack(const ResourcePackStack& pk);
    void handlePackDataInfo(const ResourcePackDataInfo& pk);
    void handlePackChunkData(const ResourcePackChunkData& pk);

    RakNet rak_;
    BatchCodec codec_;
    LoginIdentity identity_;
    PacketHandler onPacket_;
    DisconnectHandler onDisconnect_;
    std::string serverAddress_;
    bool connected_ = false;
    bool encryptionEnabled_ = false;
    int64_t inputTick_ = 0;

    struct PendingPack {
        DownloadedResourcePack pack;
        uint32_t chunkCount = 0;
        std::set<uint32_t> chunksReceived;
        bool infoReceived = false;
        bool finished = false;
    };
    std::vector<ResourcePackInfo> offeredPacks_;
    std::map<std::string, PendingPack> pendingPacks_; // key: uuid_canonicalVersion
    std::vector<DownloadedResourcePack> packs_;
    bool packsRequested_ = false;
    bool allPacksDownloadedSent_ = false;
    bool packNegotiationDone_ = false;
    std::deque<std::vector<uint8_t>> queuedPackets_;
};

} // namespace obsidian::net
