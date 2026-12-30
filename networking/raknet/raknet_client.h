// =============================================================================
// OBSIDIAN - RakNet client connection (reliability layer + handshake)
// -----------------------------------------------------------------------------
// Drives the Bedrock RakNet handshake (ping -> OCR1/OCR2 -> ConnectionRequest
// -> Accepted -> NewIncomingConnection) and then provides reliable/ordered
// message transport: message-index dedupe, per-channel ordering, split
// reassembly, datagram ACK/NACK accounting and timeout-based retransmission.
// All time comes from tick(nowMs) so tests run the protocol deterministically.
// =============================================================================
#pragma once

#include "networking/raknet/raknet_datagram.h"
#include "networking/raknet/udp_transport.h"

#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace obsidian::net::raknet {

class RakClient {
public:
    enum class State : uint8_t {
        Idle = 0,
        Pinging,       // unconnected ping sent, awaiting pong
        Connecting1,   // OCR1 sent
        Connecting2,   // OCR2 sent
        Connected,
        Disconnected,
    };

    struct Config {
        uint64_t guid = 0;
        uint16_t mtu = 1492;          // requested MTU (clamped 576..1492)
        uint64_t connectTimeoutMs = 10000;
        uint64_t pingIntervalMs = 5000;
        uint64_t ackFlushIntervalMs = 100;
        uint64_t resendBaseMs = 250;  // retransmit if RTT-based estimate lower
    };

    RakClient(IUdpTransport& transport, Config cfg);

    // --- Lifecycle -------------------------------------------------------------
    void ping(const Endpoint& server);      // one-shot server ping (MOTD)
    void connect(const Endpoint& server);
    void disconnect(const std::string& reason = "closed");
    void tick(uint64_t nowMs);

    // --- App data --------------------------------------------------------------
    // Send a Bedrock-protocol payload with the given reliability/channel.
    void send(const uint8_t* data, size_t size, uint8_t reliability = ReliableOrdered,
              uint8_t channel = 0);
    template <typename Container>
    void send(const Container& c, uint8_t reliability = ReliableOrdered,
              uint8_t channel = 0) {
        send(reinterpret_cast<const uint8_t*>(c.data()), c.size(), reliability, channel);
    }

    // --- Callbacks -------------------------------------------------------------
    std::function<void()> onConnected;
    std::function<void(const uint8_t*, size_t)> onPacket; // RakNet app payload
    std::function<void(const UnconnectedPong&)> onPong;
    std::function<void(const std::string&)> onDisconnected;

    // --- Introspection ---------------------------------------------------------
    State state() const { return state_; }
    const Endpoint& server() const { return server_; }
    uint64_t guid() const { return cfg_.guid; }
    uint16_t mtu() const { return mtu_; }
    int rtt_ms() const { return rttMs_; }

    size_t unacked_count() const { return unacked_.size(); }

private:
    // Transport plumbing.
    void handle_raw(const uint8_t* data, size_t size, const Endpoint& from);
    void handle_datagram(const uint8_t* data, size_t size);
    void handle_frame(Frame& f, uint32_t datagramSeq);
    void deliver(std::vector<uint8_t> content, uint8_t reliability, uint8_t channel,
                 uint32_t sequenceIndex, uint32_t orderIndex);

    // Sending.
    void send_frame(Frame f);
    void send_frames(std::vector<Frame> frames);
    void flush_pending_datagrams();
    void send_unconnected(const uint8_t* data, size_t size);
    void send_app(const std::vector<uint8_t>& content, uint8_t reliability, uint8_t channel);

    // ACK bookkeeping.
    void mark_received(uint32_t seq);
    void send_ack(bool nack, const std::vector<uint32_t>& seqs);
    void process_ack(const std::vector<uint32_t>& seqs);
    void resend_expired(uint64_t nowMs);
    void maybe_nack();

    // Reliability helpers.
    bool message_already_received(uint32_t idx);
    void note_message_received(uint32_t idx);

    IUdpTransport& transport_;
    Config cfg_;
    Endpoint server_{};
    State state_ = State::Idle;
    uint16_t mtu_ = 1492;           // negotiated (reply to OCR2)
    uint64_t nowMs_ = 0;
    uint64_t lastSendMs_ = 0;
    uint64_t lastReceiveMs_ = 0;
    uint64_t phaseStartMs_ = 0;
    uint64_t lastPingMs_ = 0;
    uint64_t lastAckFlushMs_ = 0;
    uint64_t connectedAtMs_ = 0;
    int rttMs_ = 0;

    // Counters (wrap at 2^24).
    uint32_t datagramSeq_ = 0;
    uint32_t messageIndex_ = 0;
    uint32_t orderIndex_[32]{};
    uint16_t splitId_ = 0;

    // Unconnected ping correlation (time sent -> expected pong).
    uint64_t pendingPingTime_ = 0;
    bool pingSent_ = false;

    // Datagram receive window / ACK generation.
    uint32_t highestDatagramSeq_ = 0;
    bool haveDatagramSeq_ = false;
    std::unordered_set<uint32_t> receivedSeqs_;
    std::unordered_set<uint32_t> ackPending_;
    std::unordered_set<uint32_t> nacked_;

    // Retransmission: datagram seq -> encoded frames + send time.
    struct SentDatagram {
        std::vector<std::vector<uint8_t>> frames; // full encoded frame bytes
        uint64_t sentTimeMs = 0;
    };
    std::map<uint32_t, SentDatagram> unacked_;
    std::vector<std::vector<uint8_t>> outgoing_; // frames queued for next datagram

    // Reliable message dedupe window.
    uint32_t highestMessageIdx_ = 0;
    bool haveMessageIdx_ = false;
    std::unordered_set<uint32_t> receivedMessages_;

    // Per-channel ordering (ReliableOrdered): expected index + holdback map.
    uint32_t expectedOrder_[32]{};
    bool haveOrder_[32]{};
    std::unordered_map<uint32_t, std::vector<std::vector<uint8_t>>> orderedHold_[32];

    // Sequenced channels: last delivered sequence index.
    uint32_t lastSequenced_[32]{};

    // Split reassembly.
    struct SplitAssembly {
        uint32_t count = 0;
        size_t got = 0;
        std::map<uint32_t, std::vector<uint8_t>> parts;
        uint64_t startedMs = 0;
    };
    std::unordered_map<uint16_t, SplitAssembly> splits_;

    // ConnectedPing correlation.
    std::deque<uint64_t> pendingPings_;
};

} // namespace obsidian::net::raknet
