// OBSIDIAN - RakNet client connection implementation.
#include "networking/raknet/raknet_client.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace obsidian::net::raknet {
namespace {
constexpr size_t kUdpOverhead = 28;   // IP + UDP header bytes
constexpr size_t kDatagramHeader = 4; // flag + u24 sequence
constexpr uint16_t kMinMtu = 576;
constexpr uint16_t kMaxMtu = 1492;
constexpr size_t kMaxSplitAssemblies = 4096;
constexpr size_t kSeqWindow = 4096;

uint16_t clamp_mtu(uint16_t mtu) {
    return mtu < kMinMtu ? kMinMtu : (mtu > kMaxMtu ? kMaxMtu : mtu);
}
} // namespace

RakClient::RakClient(IUdpTransport& transport, Config cfg)
    : transport_(transport), cfg_(cfg) {
    cfg_.mtu = clamp_mtu(cfg_.mtu);
    mtu_ = cfg_.mtu;
    for (int i = 0; i < 32; ++i) {
        orderIndex_[i] = 0;
        expectedOrder_[i] = 0;
        haveOrder_[i] = false;
        lastSequenced_[i] = 0;
    }
    transport_.set_recv([this](const uint8_t* d, size_t n, const Endpoint& from) {
        handle_raw(d, n, from);
    });
}

// --- Lifecycle ---------------------------------------------------------------

void RakClient::ping(const Endpoint& server) {
    server_ = server;
    ByteWriter w;
    write_unconnected_ping(w, nowMs_, cfg_.guid);
    send_unconnected(w.data().data(), w.size());
    pingSent_ = true;
    state_ = State::Pinging;
    phaseStartMs_ = nowMs_;
}

void RakClient::connect(const Endpoint& server) {
    server_ = server;
    state_ = State::Connecting1;
    phaseStartMs_ = nowMs_;
    ByteWriter w;
    write_open_connection_request_1(w, cfg_.mtu);
    send_unconnected(w.data().data(), w.size());
}

void RakClient::disconnect(const std::string& reason) {
    if (state_ == State::Connected) {
        ByteWriter w;
        write_disconnect(w);
        send_unconnected(w.data().data(), w.size());
    }
    state_ = State::Disconnected;
    if (onDisconnected) onDisconnected(reason);
}

void RakClient::send_unconnected(const uint8_t* data, size_t size) {
    transport_.send_to(data, size, server_);
    lastSendMs_ = nowMs_;
}

// --- Tick --------------------------------------------------------------------

void RakClient::tick(uint64_t nowMs) {
    nowMs_ = nowMs;

    // Phase timeouts.
    if (state_ == State::Pinging || state_ == State::Connecting1 || state_ == State::Connecting2) {
        if (nowMs - phaseStartMs_ > cfg_.connectTimeoutMs) {
            disconnect(state_ == State::Pinging ? "ping timeout" : "connect timeout");
            return;
        }
    }
    if (state_ == State::Connected) {
        // Periodic keep-alive ping.
        if (nowMs - lastPingMs_ >= cfg_.pingIntervalMs) {
            ByteWriter w;
            write_connected_ping(w, nowMs_);
            Frame f;
            f.reliability = Reliable;
            f.payload.assign(w.data().begin(), w.data().end());
            f.messageIndex = messageIndex_++;
            send_frame(std::move(f));
            pendingPings_.push_back(nowMs);
            lastPingMs_ = nowMs;
        }
        // Dead connection detection.
        if (lastReceiveMs_ != 0 && nowMs - lastReceiveMs_ > cfg_.connectTimeoutMs) {
            disconnect("connection timed out");
            return;
        }
        // Flush pending datagrams built up by send().
        flush_pending_datagrams();
        resend_expired(nowMs);
        // ACK/NACK flush on the 100ms cadence.
        if (nowMs - lastAckFlushMs_ >= cfg_.ackFlushIntervalMs) {
            lastAckFlushMs_ = nowMs;
            if (!ackPending_.empty()) {
                std::vector<uint32_t> seqs(ackPending_.begin(), ackPending_.end());
                send_ack(false, seqs);
                ackPending_.clear();
            }
            maybe_nack();
        }
    }
}

// --- Receiving ---------------------------------------------------------------

void RakClient::handle_raw(const uint8_t* data, size_t size, const Endpoint& from) {
    if (state_ == State::Disconnected || size == 0) return;
    if (from != server_ && !(state_ == State::Idle)) return; // only our peer
    lastReceiveMs_ = nowMs_;
    uint8_t id = data[0];

    if ((id & kFlagDatagram) != 0 && (id & kFlagValid) != 0 && state_ == State::Connected) {
        handle_datagram(data, size);
        return;
    }
    if ((id & (kFlagACK | kFlagNACK)) != 0) {
        bool nack = false;
        std::vector<uint32_t> seqs;
        if (parse_ack_records(data, size, nack, seqs)) {
            if (nack) {
                // Resend immediately.
                for (uint32_t s : seqs) {
                    auto it = unacked_.find(s);
                    if (it != unacked_.end()) {
                        for (auto& enc : it->second.frames) outgoing_.push_back(enc);
                        unacked_.erase(it);
                    }
                }
                flush_pending_datagrams();
            } else {
                process_ack(seqs);
            }
        }
        return;
    }

    // Offline handshake messages.
    switch (id) {
        case IDUnconnectedPong: {
            UnconnectedPong pong;
            if (parse_unconnected_pong(data + 1, size - 1, pong) && onPong) onPong(pong);
            break;
        }
        case IDOpenConnectionReply1: {
            OpenConnectionReply1 reply;
            if (!parse_open_connection_reply_1(data + 1, size - 1, reply)) return;
            if (reply.hasSecurity) return; // cookie security not supported yet
            mtu_ = clamp_mtu(reply.mtu);
            state_ = State::Connecting2;
            phaseStartMs_ = nowMs_;
            ByteWriter w;
            uint8_t ip4[4] = {(uint8_t)((server_.ip >> 24) & 0xFF), (uint8_t)((server_.ip >> 16) & 0xFF),
                              (uint8_t)((server_.ip >> 8) & 0xFF), (uint8_t)(server_.ip & 0xFF)};
            write_open_connection_request_2(w, ip4, server_.port, mtu_, cfg_.guid);
            send_unconnected(w.data().data(), w.size());
            break;
        }
        case IDOpenConnectionReply2: {
            OpenConnectionReply2 reply;
            if (!parse_open_connection_reply_2(data + 1, size - 1, reply)) return;
            mtu_ = clamp_mtu(reply.mtu);
            state_ = State::Connected;
            connectedAtMs_ = nowMs_;
            lastReceiveMs_ = nowMs_;
            lastPingMs_ = nowMs_;
            ByteWriter w;
            write_connection_request(w, cfg_.guid, nowMs_);
            // ConnectionRequest travels as a reliable frame in a datagram.
            Frame f;
            f.reliability = Reliable;
            f.payload.assign(w.data().begin(), w.data().end());
            f.messageIndex = messageIndex_++;
            send_frame(std::move(f));
            flush_pending_datagrams();
            if (onConnected) onConnected();
            break;
        }
        case IDIncompatibleProtocolVersion: {
            IncompatibleProtocol ip;
            if (parse_incompatible_protocol(data + 1, size - 1, ip)) {
                state_ = State::Disconnected;
                if (onDisconnected)
                    onDisconnected("incompatible RakNet protocol " + std::to_string(ip.protocol));
            }
            break;
        }
        case IDConnectedPing: {
            ByteReader r(data + 1, size - 1);
            uint64_t t = r.u64();
            ByteWriter w;
            write_connected_pong(w, t, nowMs_);
            Frame f;
            f.reliability = Unreliable;
            f.payload.assign(w.data().begin(), w.data().end());
            send_frame(std::move(f));
            flush_pending_datagrams();
            break;
        }
        case IDConnectedPong: {
            ByteReader r(data + 1, size - 1);
            uint64_t pingTime = r.u64();
            if (!pendingPings_.empty()) {
                // Match against the oldest outstanding ping.
                uint64_t sent = pendingPings_.front();
                pendingPings_.pop_front();
                int sample = (int)(nowMs_ - sent);
                (void)pingTime;
                rttMs_ = rttMs_ == 0 ? sample : (rttMs_ * 3 + sample) / 4;
            }
            break;
        }
        case IDDetectLostConnections:
        case IDDisconnectNotification: {
            disconnect("server disconnected");
            break;
        }
        case IDConnectionRequestAccepted: {
            // Completing handshake: reply NewIncomingConnection (reliable).
            ByteWriter w;
            write_new_incoming_connection(w, 0, 0, connectedAtMs_, nowMs_);
            Frame f;
            f.reliability = Reliable;
            f.payload.assign(w.data().begin(), w.data().end());
            f.messageIndex = messageIndex_++;
            send_frame(std::move(f));
            flush_pending_datagrams();
            break;
        }
        default:
            break; // unknown offline message: ignore
    }
}

void RakClient::handle_datagram(const uint8_t* data, size_t size) {
    // `data` still includes the flag byte; parse the body after it.
    uint32_t seq = 0;
    std::vector<Frame> frames;
    if (!parse_datagram_frames(data + 1, size - 1, seq, frames)) return;
    mark_received(seq);
    for (auto& f : frames) handle_frame(f, seq);
}

void RakClient::handle_frame(Frame& f, uint32_t /*datagramSeq*/) {
    // Split reassembly first.
    if (f.split) {
        auto& slot = splits_[f.splitId];
        if (slot.got == 0) {
            slot.count = f.splitCount;
            slot.startedMs = nowMs_;
            if (splits_.size() > kMaxSplitAssemblies) {
                // Evict the oldest stale assembly.
                uint16_t oldest = splits_.begin()->first;
                for (auto& [id, s] : splits_)
                    if (s.startedMs < splits_[oldest].startedMs) oldest = id;
                splits_.erase(oldest);
            }
        }
        if (slot.count != f.splitCount) { splits_.erase(f.splitId); return; }
        if (slot.parts.find(f.splitIndex) != slot.parts.end()) return; // duplicate part
        slot.parts[f.splitIndex] = std::move(f.payload);
        if (++slot.got < slot.count) return;
        // Reassemble in order.
        std::vector<uint8_t> full;
        full.reserve(slot.parts.size() * 1024);
        for (uint32_t i = 0; i < slot.count; ++i) {
            auto it = slot.parts.find(i);
            if (it == slot.parts.end()) { splits_.erase(f.splitId); return; }
            full.insert(full.end(), it->second.begin(), it->second.end());
        }
        splits_.erase(f.splitId);
        Frame assembled;
        assembled.reliability = f.reliability;
        assembled.messageIndex = f.messageIndex;
        assembled.orderIndex = f.orderIndex;
        assembled.orderChannel = f.orderChannel;
        assembled.sequenceIndex = f.sequenceIndex;
        assembled.payload = std::move(full);
        f = std::move(assembled);
    }

    // Reliable dedupe.
    if (is_reliable(f.reliability) && message_already_received(f.messageIndex)) return;
    if (is_reliable(f.reliability)) note_message_received(f.messageIndex);

    deliver(std::move(f.payload), f.reliability, f.orderChannel, f.sequenceIndex, f.orderIndex);
}

void RakClient::deliver(std::vector<uint8_t> content, uint8_t reliability, uint8_t channel,
                        uint32_t sequenceIndex, uint32_t orderIndex) {
    if (channel >= 32) return;
    // RakNet-internal messages ride inside datagrams and must be consumed by
    // this layer, never delivered to the app.
    if (!content.empty()) {
        switch (content[0]) {
            case IDConnectionRequestAccepted: {
                // Handshake completion: reply NewIncomingConnection (reliable).
                ByteWriter w;
                uint8_t ip4[4] = {(uint8_t)((server_.ip >> 24) & 0xFF),
                                  (uint8_t)((server_.ip >> 16) & 0xFF),
                                  (uint8_t)((server_.ip >> 8) & 0xFF),
                                  (uint8_t)(server_.ip & 0xFF)};
                write_new_incoming_connection(w, ip4, server_.port, connectedAtMs_, nowMs_);
                Frame f;
                f.reliability = Reliable;
                f.payload.assign(w.data().begin(), w.data().end());
                f.messageIndex = messageIndex_++;
                send_frame(std::move(f));
                flush_pending_datagrams();
                return;
            }
            case IDNewIncomingConnection:
            case IDConnectionRequest:
                return; // server->client direction only; ignore
            // Ping/pong and disconnect notices travel unreliable in real
            // RakNet; app payloads (which may start with the same byte) ride
            // reliable, so gate the internal consumption on reliability.
            case IDConnectedPing: {
                if (reliability != Unreliable) break;
                ByteReader r(content.data() + 1, content.size() - 1);
                uint64_t t = r.u64();
                ByteWriter w;
                write_connected_pong(w, t, nowMs_);
                Frame f;
                f.reliability = Unreliable;
                f.payload.assign(w.data().begin(), w.data().end());
                send_frame(std::move(f));
                flush_pending_datagrams();
                return;
            }
            case IDConnectedPong: {
                if (reliability != Unreliable) break;
                ByteReader r(content.data() + 1, content.size() - 1);
                r.u64(); // pingTime (echo)
                if (!pendingPings_.empty()) {
                    uint64_t sent = pendingPings_.front();
                    pendingPings_.pop_front();
                    int sample = (int)(nowMs_ - sent);
                    rttMs_ = rttMs_ == 0 ? sample : (rttMs_ * 3 + sample) / 4;
                }
                return;
            }
            case IDDetectLostConnections:
            case IDDisconnectNotification:
                if (reliability != Unreliable) break;
                disconnect("server disconnected");
                return;
            default:
                break; // app payload
        }
    }
    // Sequenced channels order by sequenceIndex and drop stale frames.
    if (is_sequenced(reliability)) {
        if (haveOrder_[channel] && !seq_after(sequenceIndex, lastSequenced_[channel])) return;
        lastSequenced_[channel] = sequenceIndex;
        haveOrder_[channel] = true;
        if (onPacket) onPacket(content.data(), content.size());
        return;
    }
    // ReliableOrdered channels hold back frames until every predecessor arrived.
    if (reliability == ReliableOrdered) {
        if (!haveOrder_[channel]) {
            expectedOrder_[channel] = orderIndex;
            haveOrder_[channel] = true;
        }
        if (orderIndex == expectedOrder_[channel]) {
            if (onPacket) onPacket(content.data(), content.size());
            ++expectedOrder_[channel];
            // Drain any held-back successors.
            auto& hold = orderedHold_[channel];
            for (auto it = hold.find(expectedOrder_[channel]);
                 it != hold.end();
                 it = hold.find(expectedOrder_[channel])) {
                for (auto& pkt : it->second)
                    if (onPacket) onPacket(pkt.data(), pkt.size());
                hold.erase(it);
                ++expectedOrder_[channel];
            }
        } else if (seq_after(expectedOrder_[channel], orderIndex)) {
            return; // duplicate / too old
        } else {
            auto& hold = orderedHold_[channel];
            if (hold.size() > 4096) hold.clear();
            hold[orderIndex].push_back(std::move(content));
        }
        return;
    }
    if (onPacket) onPacket(content.data(), content.size());
}

// --- Sending -----------------------------------------------------------------

void RakClient::send(const uint8_t* data, size_t size, uint8_t reliability, uint8_t channel) {
    if (state_ != State::Connected || channel >= 32) return;
    size_t overhead = 3 + (is_reliable(reliability) ? 3 : 0) +
                      (is_sequenced(reliability) ? 3 : 0) +
                      (is_ordered(reliability) ? 4 : 0);
    size_t maxChunk = mtu_ - kUdpOverhead - kDatagramHeader - overhead - 10 /*split*/;
    size_t chunkCount = (size + maxChunk - 1) / maxChunk;
    if (chunkCount == 0) chunkCount = 1;

    uint16_t mySplitId = 0;
    bool doSplit = chunkCount > 1;
    if (doSplit) mySplitId = splitId_++;

    // RakNet semantics: all parts of one message share the same
    // messageIndex (dedupe happens per message after reassembly) and the
    // same orderIndex/sequenceIndex (ordering is per message).
    uint32_t msgIdx = 0, ordIdx = 0;
    if (is_reliable(reliability)) msgIdx = messageIndex_++;
    if (is_ordered(reliability)) ordIdx = orderIndex_[channel]++;

    for (size_t i = 0; i < chunkCount; ++i) {
        size_t off = i * maxChunk;
        size_t len = std::min(maxChunk, size - off);
        Frame f;
        f.reliability = reliability;
        f.payload.assign(data + off, data + off + len);
        if (doSplit) {
            f.split = true;
            f.splitCount = (uint32_t)chunkCount;
            f.splitIndex = (uint32_t)i;
            f.splitId = mySplitId;
        }
        f.messageIndex = msgIdx;
        f.orderIndex = ordIdx;
        f.orderChannel = channel;
        if (is_sequenced(reliability)) f.sequenceIndex = ordIdx;
        send_frame(std::move(f));
    }
    flush_pending_datagrams();
}

void RakClient::send_frame(Frame f) {
    ByteWriter w;
    write_frame(w, f);
    outgoing_.push_back(w.data());
    // Reliable frames must be buffered for retransmission once their datagram
    // sequence is assigned; that happens in flush_pending_datagrams().
}

void RakClient::flush_pending_datagrams() {
    if (outgoing_.empty()) return;
    size_t maxBody = mtu_ - kUdpOverhead;
    std::vector<std::vector<uint8_t>> batch;
    size_t acc = kDatagramHeader;
    auto flushBatch = [&]() {
        if (batch.empty()) return;
        uint32_t seq = datagramSeq_++;
        ByteWriter w;
        write_datagram_header(w, seq);
        std::vector<std::vector<uint8_t>> copies;
        for (auto& enc : batch) {
            w.bytes(enc.data(), enc.size());
            copies.push_back(enc);
        }
        bool anyReliable = false;
        for (auto& enc : batch) {
            // A frame is reliable iff its reliability nibble says so; recover
            // by reading the header byte.
            uint8_t header = enc[0];
            if (is_reliable((header >> 5) & 7)) anyReliable = true;
        }
        transport_.send_to(w.data().data(), w.size(), server_);
        lastSendMs_ = nowMs_;
        if (anyReliable) unacked_[seq] = {std::move(copies), nowMs_};
        batch.clear();
        acc = kDatagramHeader;
    };

    for (auto& enc : outgoing_) {
        if (acc + enc.size() > maxBody && !batch.empty()) flushBatch();
        // Oversized single frame (never happens for app data; guards anyway).
        if (enc.size() + kDatagramHeader > maxBody) {
            batch.push_back(enc);
            flushBatch();
            continue;
        }
        batch.push_back(enc);
        acc += enc.size();
    }
    outgoing_.clear();
    flushBatch();
}

void RakClient::send_ack(bool nack, const std::vector<uint32_t>& seqs) {
    ByteWriter w;
    write_ack_records(w, nack, seqs);
    transport_.send_to(w.data().data(), w.size(), server_);
}

void RakClient::process_ack(const std::vector<uint32_t>& seqs) {
    for (uint32_t s : seqs) {
        auto it = unacked_.find(s);
        if (it == unacked_.end()) continue;
        int sample = (int)(nowMs_ - it->second.sentTimeMs);
        if (sample >= 0 && sample < 60000)
            rttMs_ = rttMs_ == 0 ? sample : (rttMs_ * 3 + sample) / 4;
        unacked_.erase(it);
    }
}

void RakClient::resend_expired(uint64_t nowMs) {
    uint64_t delay = (uint64_t)std::max<long>(cfg_.resendBaseMs,
                                              rttMs_ + rttMs_ / 2);
    std::vector<std::vector<uint8_t>> toResend;
    std::vector<uint32_t> expired;
    for (auto& [seq, d] : unacked_) {
        if (nowMs - d.sentTimeMs >= delay) {
            for (auto& enc : d.frames) toResend.push_back(enc);
            expired.push_back(seq);
        }
    }
    if (expired.empty()) return;
    for (uint32_t s : expired) unacked_.erase(s);
    for (auto& enc : toResend) outgoing_.push_back(std::move(enc));
    flush_pending_datagrams();
}

void RakClient::mark_received(uint32_t seq) {
    if (!haveDatagramSeq_ || seq_after(seq, highestDatagramSeq_)) {
        highestDatagramSeq_ = seq;
        haveDatagramSeq_ = true;
    }
    receivedSeqs_.insert(seq);
    ackPending_.insert(seq);
    // Bound the receive-window bookkeeping: drop entries far behind the high
    // watermark (their ACK opportunity has passed).
    if (receivedSeqs_.size() > kSeqWindow) {
        for (auto it = receivedSeqs_.begin(); it != receivedSeqs_.end();) {
            uint32_t s = *it;
            uint32_t behind = (highestDatagramSeq_ - s) & 0xFFFFFF;
            if (behind > kSeqWindow && behind < 0x800000)
                it = receivedSeqs_.erase(it);
            else
                ++it;
        }
    }
}

void RakClient::maybe_nack() {
    if (!haveDatagramSeq_) return;
    std::vector<uint32_t> missing;
    uint32_t hi = highestDatagramSeq_;
    uint32_t lo = hi > 512 ? hi - 512 : 0;
    for (uint32_t s = lo; s != hi; s = (s + 1) & 0xFFFFFF) {
        if (receivedSeqs_.count(s)) continue;
        if (nacked_.count(s)) continue;
        missing.push_back(s);
        nacked_.insert(s);
    }
    // Bound the nack bookkeeping.
    if (nacked_.size() > kSeqWindow * 2) nacked_.clear();
    if (!missing.empty()) send_ack(true, missing);
}

bool RakClient::message_already_received(uint32_t idx) {
    if (!haveMessageIdx_) return false;
    if (seq_after(idx, highestMessageIdx_)) return false;
    uint32_t lo = highestMessageIdx_ > kSeqWindow ? highestMessageIdx_ - kSeqWindow : 0;
    if (idx < lo && (highestMessageIdx_ - idx) > kSeqWindow) return true; // ancient
    return receivedMessages_.count(idx) != 0;
}

void RakClient::note_message_received(uint32_t idx) {
    if (!haveMessageIdx_ || seq_after(idx, highestMessageIdx_)) {
        highestMessageIdx_ = idx;
        haveMessageIdx_ = true;
    }
    receivedMessages_.insert(idx);
    if (receivedMessages_.size() > kSeqWindow) {
        // Drop entries far below the high watermark.
        uint32_t lo = highestMessageIdx_ > kSeqWindow ? highestMessageIdx_ - kSeqWindow : 0;
        for (auto it = receivedMessages_.begin(); it != receivedMessages_.end();) {
            if ((*it < lo) && (highestMessageIdx_ - *it) > kSeqWindow)
                it = receivedMessages_.erase(it);
            else
                ++it;
        }
    }
}

} // namespace obsidian::net::raknet
