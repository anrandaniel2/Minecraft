#pragma once
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <netinet/in.h>

namespace obsidian::net {

// RakNet 11 client transport used by Minecraft: Bedrock Edition.
class RakNet {
public:
    static constexpr uint8_t ProtocolVersion = 11;
    static constexpr uint16_t DefaultMtu = 1492;

    struct PingResult {
        bool ok = false;
        int64_t serverGuid = 0;
        int64_t ping = 0;
        std::string motd;           // "MOTD;Protocol;Version;Players;MaxPlayers;ServerGUID;..."
        std::string serverName;
        std::string gameVersion;
        int playerCount = 0;
        int maxPlayers = 0;
        uint32_t protocolVersion = 0;
    };

    ~RakNet();
    RakNet() = default;
    RakNet(const RakNet&) = delete;
    RakNet& operator=(const RakNet&) = delete;

    // Offline server status probe (UnconnectedPing / UnconnectedPong).
    static PingResult ping(const std::string& host, uint16_t port, int timeoutMs = 2000);

    bool connect(const std::string& host, uint16_t port, int timeoutMs = 12000);
    bool connected() const { return running_.load(); }
    uint16_t mtu() const { return mtu_; }
    int rttMs() const { return rttMs_.load(); }
    void send(std::vector<uint8_t> payload);
    bool poll(std::vector<uint8_t>& out, int timeoutMs = 0);
    void disconnect();

private:
    void sendRaw(const void* data, size_t len);
    bool recvTimeout(uint8_t* buf, size_t& len, int timeoutMs);
    void runReceiveLoop();
    void processDatagram(const uint8_t* data, size_t len);
    void processEncapsulated(const uint8_t* data, size_t len);
    void sendAck(uint8_t flag, const std::vector<uint32_t>& seqs);
    void resendLost(const std::vector<uint32_t>& seqs);
    void flushAcks();
    void tick();

    int fd_ = -1;
    sockaddr_in server_{};
    uint16_t mtu_ = DefaultMtu;
    int64_t clientGuid_ = 0;
    int64_t serverGuid_ = 0;
    uint32_t cookie_ = 0;
    bool serverSecurity_ = false;

    std::atomic<bool> running_{false};
    std::thread recvThread_;

    std::mutex sendMu_;
    uint32_t sendSeq_ = 0;
    uint32_t messageIndex_ = 0;
    uint32_t orderIndex_ = 0;
    struct SentDatagram {
        uint32_t seq;
        std::vector<uint8_t> data;
        int64_t lastSent;
        int attempts;
    };
    std::map<uint32_t, SentDatagram> unacked_;

    std::mutex recvMu_;
    uint32_t expectedSeq_ = 0;
    uint64_t seenWindow_ = 0;
    std::vector<uint32_t> ackQueue_, nackQueue_;
    int64_t lastAckFlush_ = 0;
    std::map<uint16_t, std::vector<std::vector<uint8_t>>> splits_;
    std::map<uint32_t, std::vector<uint8_t>> ordered_;
    uint32_t nextOrder_ = 0;
    std::deque<std::vector<uint8_t>> ready_;
    std::condition_variable readyCv_;
    std::atomic<int> rttMs_{0};
    int64_t lastPing_ = 0;
    int64_t lastTick_ = 0;
};

} // namespace obsidian::net
