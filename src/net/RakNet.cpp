#include "net/RakNet.h"
#include "core/Log.h"
#include "core/Profiler.h"
#include "core/Crypto.h"

#include <arpa/inet.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
#include <netdb.h>
#include <cstring>
#include <chrono>
#include <algorithm>
#include <stdexcept>

namespace obsidian::net {
namespace {

constexpr uint8_t MAGIC[16] = {0x00, 0xff, 0xff, 0x00, 0xfe, 0xfe, 0xfe, 0xfe,
                               0xfd, 0xfd, 0xfd, 0xfd, 0x12, 0x34, 0x56, 0x78};
constexpr uint8_t ID_UNCONNECTED_PING = 0x01;
constexpr uint8_t ID_UNCONNECTED_PONG = 0x1c;
constexpr uint8_t ID_OPEN_CONNECTION_REQUEST_1 = 0x05;
constexpr uint8_t ID_OPEN_CONNECTION_REPLY_1 = 0x06;
constexpr uint8_t ID_OPEN_CONNECTION_REQUEST_2 = 0x07;
constexpr uint8_t ID_OPEN_CONNECTION_REPLY_2 = 0x08;
constexpr uint8_t ID_CONNECTION_REQUEST = 0x09;
constexpr uint8_t ID_CONNECTION_REQUEST_ACCEPTED = 0x10;
constexpr uint8_t ID_NEW_INCOMING_CONNECTION = 0x13;
constexpr uint8_t ID_DISCONNECT_NOTIFICATION = 0x15;
constexpr uint8_t ID_INCOMPATIBLE_PROTOCOL = 0x19;
constexpr uint8_t ID_CONNECTED_PING = 0x00;
constexpr uint8_t ID_CONNECTED_PONG = 0x03;
constexpr uint8_t FLAG_DATAGRAM = 0x80;
constexpr uint8_t FLAG_ACK = 0x40;
constexpr uint8_t FLAG_NACK = 0x20;
constexpr uint8_t SPLIT_FLAG = 0x10;
constexpr int RELIABLE_ORDERED = 3;

int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

void putU16BE(std::vector<uint8_t>& b, uint16_t v) { b.push_back(v >> 8); b.push_back(v & 0xff); }
void putU32BE(std::vector<uint8_t>& b, uint32_t v) {
    b.push_back((v >> 24) & 0xff); b.push_back((v >> 16) & 0xff);
    b.push_back((v >> 8) & 0xff); b.push_back(v & 0xff);
}
void putU64BE(std::vector<uint8_t>& b, uint64_t v) {
    for (int i = 7; i >= 0; --i) b.push_back((v >> (8 * i)) & 0xff);
}
void putU24BE(std::vector<uint8_t>& b, uint32_t v) {
    b.push_back((v >> 16) & 0xff); b.push_back((v >> 8) & 0xff); b.push_back(v & 0xff);
}
uint16_t getU16BE(const uint8_t* p) { return uint16_t((p[0] << 8) | p[1]); }
uint32_t getU24BE(const uint8_t* p) { return (uint32_t(p[0]) << 16) | (uint32_t(p[1]) << 8) | p[2]; }
uint32_t getU32BE(const uint8_t* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}
uint64_t getU64BE(const uint8_t* p) {
    uint64_t v = 0; for (int i = 0; i < 8; ++i) v = (v << 8) | p[i]; return v;
}
void putMagic(std::vector<uint8_t>& b) { b.insert(b.end(), MAGIC, MAGIC + 16); }

struct Address {
    uint8_t version = 0; // 0 = IPv4, 1 = IPv6
    uint8_t ip[16]{};
    uint16_t port = 0;
    size_t encodedSize() const { return version == 0 ? 7 : 25; }
    void encode(std::vector<uint8_t>& b) const {
        b.push_back(version);
        if (version == 0) {
            b.insert(b.end(), ip, ip + 4);
        } else {
            putU16BE(b, port);
            b.push_back(0); // flow label
            b.insert(b.end(), ip, ip + 16);
        }
        if (version == 0) putU16BE(b, port);
    }
};
Address addressFromSock(const sockaddr_in& s) {
    Address a; a.version = 0; a.port = ntohs(s.sin_port);
    std::memcpy(a.ip, &s.sin_addr, 4);
    return a;
}
Address parseAddress(const uint8_t* p, size_t len, size_t& consumed) {
    Address a;
    if (len < 1) { consumed = 0; return a; }
    a.version = p[0];
    if (a.version == 0) {
        if (len < 7) { consumed = 0; return a; }
        std::memcpy(a.ip, p + 1, 4);
        a.port = getU16BE(p + 5);
        consumed = 7;
    } else if (a.version == 1) {
        if (len < 25) { consumed = 0; return a; }
        a.port = getU16BE(p + 1);
        std::memcpy(a.ip, p + 4, 16);
        consumed = 25;
    } else consumed = 0;
    return a;
}

bool resolve(const std::string& host, uint16_t port, sockaddr_in& out) {
    std::memset(&out, 0, sizeof(out));
    out.sin_family = AF_INET;
    out.sin_port = htons(port);
    if (inet_pton(AF_INET, host.c_str(), &out.sin_addr) == 1) return true;
    addrinfo hints{}; hints.ai_family = AF_INET; hints.ai_socktype = SOCK_DGRAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) return false;
    out.sin_addr = reinterpret_cast<sockaddr_in*>(res->ai_addr)->sin_addr;
    freeaddrinfo(res);
    return true;
}

bool waitReadable(int fd, int timeoutMs) {
    pollfd p{fd, POLLIN, 0};
    return poll(&p, 1, timeoutMs) > 0 && (p.revents & POLLIN);
}

} // namespace

RakNet::~RakNet() { disconnect(); }

RakNet::PingResult RakNet::ping(const std::string& host, uint16_t port, int timeoutMs) {
    PingResult r;
    sockaddr_in addr;
    if (!resolve(host, port, addr)) return r;
    int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return r;
    std::vector<uint8_t> pk;
    pk.push_back(ID_UNCONNECTED_PING);
    putU64BE(pk, static_cast<uint64_t>(nowMs()));
    putMagic(pk);
    putU64BE(pk, static_cast<uint64_t>(-1234567LL));
    sendto(fd, pk.data(), pk.size(), 0, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    std::vector<uint8_t> buf(2048);
    auto deadline = nowMs() + timeoutMs;
    while (nowMs() < deadline) {
        int remain = int(deadline - nowMs());
        if (!waitReadable(fd, remain)) continue;
        ssize_t n = recvfrom(fd, buf.data(), buf.size(), 0, nullptr, nullptr);
        if (n < 34 || buf[0] != ID_UNCONNECTED_PONG) continue;
        r.ok = true;
        r.ping = nowMs() - int64_t(getU64BE(buf.data() + 1));
        r.serverGuid = static_cast<int64_t>(getU64BE(buf.data() + 9));
        uint16_t len = getU16BE(buf.data() + 33);
        if (len > 0 && 35 + len <= size_t(n))
            r.motd.assign(reinterpret_cast<const char*>(buf.data() + 35), len);
        // MOTD format: "Edition;MOTD;Protocol;Version;Players;MaxPlayers;ServerGUID;..."
        size_t pos = 0;
        auto field = [&]() -> std::string {
            size_t end = r.motd.find(';', pos);
            std::string s = end == std::string::npos ? r.motd.substr(pos) : r.motd.substr(pos, end - pos);
            pos = end == std::string::npos ? r.motd.size() : end + 1;
            return s;
        };
        (void)field(); // edition
        r.serverName = field();
        try { r.protocolVersion = std::stoul(field()); } catch (...) {}
        r.gameVersion = field();
        try { r.playerCount = std::stoi(field()); } catch (...) {}
        try { r.maxPlayers = std::stoi(field()); } catch (...) {}
        break;
    }
    ::close(fd);
    return r;
}

bool RakNet::connect(const std::string& host, uint16_t port, int timeoutMs) {
    if (!resolve(host, port, server_)) { Log::error("RakNet: could not resolve " + host); return false; }
    clientGuid_ = -int64_t(std::abs(int64_t(crypto::randomBytes(8)[0]) << 56 | int64_t(nowMs())));
    auto deadline = nowMs() + timeoutMs;
    fd_ = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (fd_ < 0) return false;

    // MTU discovery (probe 1492 then fallback).
    uint16_t probeMtu = DefaultMtu;
    const uint16_t probes[] = {DefaultMtu, 1200, 576};
    std::vector<uint8_t> reply(2048);
    bool gotReply1 = false;
    for (uint16_t m : probes) {
        std::vector<uint8_t> req;
        req.push_back(ID_OPEN_CONNECTION_REQUEST_1);
        putMagic(req);
        req.push_back(ProtocolVersion);
        req.resize(std::max<size_t>(size_t(m) - 28, req.size()), 0);
        for (int attempt = 0; attempt < 3 && nowMs() < deadline; ++attempt) {
            sendto(fd_, req.data(), req.size(), 0, reinterpret_cast<sockaddr*>(&server_), sizeof(server_));
            int rem = int(deadline - nowMs());
            if (!waitReadable(fd_, std::min(400, rem))) continue;
            ssize_t n = recvfrom(fd_, reply.data(), reply.size(), 0, nullptr, nullptr);
            if (n >= 27 && reply[0] == ID_OPEN_CONNECTION_REPLY_1 && std::memcmp(reply.data() + 1, MAGIC, 16) == 0) {
                serverGuid_ = static_cast<int64_t>(getU64BE(reply.data() + 17));
                serverSecurity_ = reply[25] != 0;
                int off = 25;
                if (serverSecurity_) { cookie_ = getU32BE(reply.data() + 25); off += 4; }
                if (size_t(n) >= size_t(off + 2)) {
                    mtu_ = getU16BE(reply.data() + off);
                    gotReply1 = true;
                    break;
                }
            }
        }
        if (gotReply1) break;
    }
    if (!gotReply1) { Log::error("RakNet: MTU discovery failed"); ::close(fd_); fd_ = -1; return false; }

    // Open connection request 2
    Address clientAddr = addressFromSock(server_);
    // Our local address as seen by the server is usually 0.0.0.0:port (server uses source addr)
    sockaddr_in local{}; socklen_t localLen = sizeof(local);
    getsockname(fd_, reinterpret_cast<sockaddr*>(&local), &localLen);
    Address localAddr = addressFromSock(local);
    std::memset(localAddr.ip, 0, 4); // RakNet convention: 0.0.0.0

    std::vector<uint8_t> req2;
    req2.push_back(ID_OPEN_CONNECTION_REQUEST_2);
    putMagic(req2);
    if (serverSecurity_) putU32BE(req2, cookie_);
    localAddr.encode(req2);
    putU16BE(req2, mtu_);
    putU64BE(req2, static_cast<uint64_t>(clientGuid_));

    bool gotReply2 = false;
    for (int attempt = 0; attempt < 4 && nowMs() < deadline; ++attempt) {
        sendto(fd_, req2.data(), req2.size(), 0, reinterpret_cast<sockaddr*>(&server_), sizeof(server_));
        int rem = int(deadline - nowMs());
        if (!waitReadable(fd_, std::min(600, rem))) continue;
        ssize_t n = recvfrom(fd_, reply.data(), reply.size(), 0, nullptr, nullptr);
        if (n >= 30 && reply[0] == ID_OPEN_CONNECTION_REPLY_2 && std::memcmp(reply.data() + 1, MAGIC, 16) == 0) {
            size_t consumed = 0;
            parseAddress(reply.data() + 24, n - 24, consumed);
            if (consumed && size_t(n) >= 24 + consumed + 3) {
                mtu_ = getU16BE(reply.data() + 24 + consumed);
                gotReply2 = true;
                break;
            }
        }
    }
    if (!gotReply2) { Log::error("RakNet: open connection request 2 failed"); ::close(fd_); fd_ = -1; return false; }

    // Connection request (reliable)
    std::vector<uint8_t> cr;
    cr.push_back(RELIABLE_ORDERED << 5);
    putU16BE(cr, uint16_t(18 << 3));
    putU24BE(cr, 0); // message index
    putU24BE(cr, 0); // order index
    cr.push_back(0); // order channel
    cr.push_back(ID_CONNECTION_REQUEST);
    putU64BE(cr, static_cast<uint64_t>(clientGuid_));
    putU64BE(cr, static_cast<uint64_t>(nowMs()));
    cr.push_back(0); // secure = false

    bool accepted = false;
    for (int attempt = 0; attempt < 6 && nowMs() < deadline; ++attempt) {
        sendto(fd_, cr.data(), cr.size(), 0, reinterpret_cast<sockaddr*>(&server_), sizeof(server_));
        int rem = int(deadline - nowMs());
        if (!waitReadable(fd_, std::min(600, rem))) continue;
        ssize_t n = recvfrom(fd_, reply.data(), reply.size(), 0, nullptr, nullptr);
        if (n > 4 && (reply[0] & FLAG_DATAGRAM)) {
            // Encapsulated connection request accepted or New Incoming Connection
            size_t off = 1 + 2 + 3 + 4; // datagram header + reliable ordered encapsulation
            if (size_t(n) > off && (reply[off] == ID_CONNECTION_REQUEST_ACCEPTED ||
                                    reply[off] == ID_NEW_INCOMING_CONNECTION)) {
                // Send ACK for this datagram to complete handshake
                std::vector<uint8_t> ack;
                ack.push_back(FLAG_ACK | 0x00);
                putU16BE(ack, 1);
                ack.push_back(1); // single
                putU24BE(ack, getU24BE(reply.data() + 1));
                sendto(fd_, ack.data(), ack.size(), 0, reinterpret_cast<sockaddr*>(&server_), sizeof(server_));
                accepted = true;
                break;
            }
        }
    }
    if (!accepted) { Log::error("RakNet: connection request timed out"); ::close(fd_); fd_ = -1; return false; }

    // After the first reliable datagram the server sends subsequent reliable
    // datagrams starting from message index 1.
    messageIndex_ = 1;
    orderIndex_ = 1;
    expectedSeq_ = 1;
    seenWindow_ = 1; // seq 0 already received
    running_ = true;
    lastTick_ = nowMs();
    recvThread_ = std::thread([this] { runReceiveLoop(); });
    Log::info("RakNet connected to " + host + ":" + std::to_string(port) + " (MTU " + std::to_string(mtu_) + ")");
    return true;
}

void RakNet::sendRaw(const void* data, size_t len) {
    if (fd_ < 0) return;
    sendto(fd_, data, len, 0, reinterpret_cast<sockaddr*>(&server_), sizeof(server_));
}

void RakNet::send(std::vector<uint8_t> payload) {
    if (!running_.load()) return;
    ScopedTimer t("RakNet::send");
    std::lock_guard g(sendMu_);
    if (payload.empty()) return;
    // Connection-level pings/pongs are sent as reliable ordered on channel 0 as well
    const size_t maxPayload = size_t(mtu_) - 28 - 3 - 10; // header + encapsulation + split
    std::vector<std::vector<uint8_t>> parts;
    for (size_t off = 0; off < payload.size(); off += maxPayload)
        parts.emplace_back(payload.begin() + off, payload.begin() + std::min(off + maxPayload, payload.size()));
    uint16_t splitId = uint16_t(messageIndex_ & 0xffff);
    for (uint32_t idx = 0; idx < parts.size(); ++idx) {
        std::vector<uint8_t> dg;
        dg.push_back(FLAG_DATAGRAM | 0x04);
        putU24BE(dg, sendSeq_);
        uint8_t hdr = uint8_t(RELIABLE_ORDERED << 5) | (parts.size() > 1 ? SPLIT_FLAG : 0);
        dg.push_back(hdr);
        putU16BE(dg, uint16_t((parts[idx].size() + (parts.size() > 1 ? 10 : 0)) << 3));
        putU24BE(dg, messageIndex_++);
        putU24BE(dg, orderIndex_);
        dg.push_back(0);
        if (parts.size() > 1) {
            putU32BE(dg, uint32_t(parts.size()));
            putU16BE(dg, splitId);
            putU32BE(dg, idx);
        }
        dg.insert(dg.end(), parts[idx].begin(), parts[idx].end());
        unacked_[sendSeq_] = {sendSeq_, dg, nowMs(), 0};
        sendRaw(dg.data(), dg.size());
        ++sendSeq_;
    }
    ++orderIndex_;
}

bool RakNet::poll(std::vector<uint8_t>& out, int timeoutMs) {
    std::unique_lock lk(recvMu_);
    if (ready_.empty() && timeoutMs > 0)
        readyCv_.wait_for(lk, std::chrono::milliseconds(timeoutMs), [&] { return !ready_.empty() || !running_.load(); });
    if (ready_.empty()) return false;
    out = std::move(ready_.front());
    ready_.pop_front();
    return true;
}

bool RakNet::recvTimeout(uint8_t* buf, size_t& len, int timeoutMs) {
    if (!waitReadable(fd_, timeoutMs)) return false;
    ssize_t n = recvfrom(fd_, buf, len, 0, nullptr, nullptr);
    if (n <= 0) return false;
    len = size_t(n);
    return true;
}

void RakNet::runReceiveLoop() {
    std::vector<uint8_t> buf(mtu_ + 128);
    while (running_.load()) {
        size_t len = buf.size();
        if (recvTimeout(buf.data(), len, 20)) processDatagram(buf.data(), len);
        if (nowMs() - lastTick_ >= 40) tick();
    }
}

void RakNet::processDatagram(const uint8_t* data, size_t len) {
    if (len < 4) return;
    uint8_t flags = data[0];
    if ((flags & FLAG_ACK) || (flags & FLAG_NACK)) {
        bool isNack = (flags & FLAG_NACK) != 0;
        uint16_t count = getU16BE(data + 1);
        size_t off = 3;
        std::vector<uint32_t> listed;
        for (uint16_t i = 0; i < count && off + 4 <= len; ++i) {
            if (data[off] == 0) {
                if (off + 7 > len) break;
                uint32_t a = getU24BE(data + off + 1), b = getU24BE(data + off + 4);
                for (uint32_t s = a; s <= b && listed.size() < 8192; ++s) listed.push_back(s);
                off += 7;
            } else {
                if (off + 4 > len) break;
                listed.push_back(getU24BE(data + off + 1));
                off += 4;
            }
        }
        if (isNack) {
            resendLost(listed);
        } else {
            std::lock_guard g(sendMu_);
            for (uint32_t s : listed) {
                auto it = unacked_.find(s);
                if (it != unacked_.end()) {
                    rttMs_ = int(nowMs() - it->second.lastSent);
                    unacked_.erase(it);
                }
            }
        }
        return;
    }
    if (!(flags & FLAG_DATAGRAM)) return;

    uint32_t seq = getU24BE(data + 1);
    std::lock_guard g(recvMu_);
    // Sliding window duplicate detection
    if (seq < expectedSeq_) {
        uint32_t diff = expectedSeq_ - seq;
        if (diff >= 1 && diff <= 64 && !(seenWindow_ & (1ULL << (diff - 1)))) {
            ackQueue_.push_back(seq);
            processEncapsulated(data + 4, len - 4);
        }
    } else {
        uint32_t diff = seq - expectedSeq_;
        if (diff < 64) {
            // Detect gap -> NACK missing
            if (diff > 0) {
                for (uint32_t m = expectedSeq_; m < seq; ++m) nackQueue_.push_back(m);
            }
            seenWindow_ = (seenWindow_ << diff) | 1;
            expectedSeq_ = seq + 1;
            ackQueue_.push_back(seq);
            processEncapsulated(data + 4, len - 4);
        }
    }
    // Drain buffered ordered packets in sequence
    while (true) {
        auto it = ordered_.find(nextOrder_);
        if (it == ordered_.end()) break;
        ready_.push_back(std::move(it->second));
        ordered_.erase(it);
        ++nextOrder_;
        readyCv_.notify_one();
    }
    flushAcks();
}

void RakNet::processEncapsulated(const uint8_t* data, size_t len) {
    if (len < 4) return;
    uint8_t hdr = data[0];
    uint8_t reliability = (hdr & 0xe0) >> 5;
    uint16_t bitLen = getU16BE(data + 1);
    size_t contentLen = bitLen >> 3;
    size_t off = 3;
    if (reliability == 2 || reliability == 3 || reliability == 4) off += 3; // message index
    if (reliability == 1 || reliability == 4) off += 3; // sequence index
    bool isOrdered = (reliability != 0 && reliability != 2);
    uint32_t orderIdx = 0;
    if (isOrdered) {
        if (off + 4 > len) return;
        orderIdx = getU24BE(data + off);
        off += 4; // order index + channel
    }
    if (off + contentLen > len) return;
    std::vector<uint8_t> content(data + off, data + off + contentLen);
    if (hdr & SPLIT_FLAG) {
        if (content.size() < 10) return;
        uint32_t count = getU32BE(content.data());
        uint16_t splitId = getU16BE(content.data() + 4);
        uint32_t idx = getU32BE(content.data() + 6);
        if (count > 512 || idx >= count) return;
        auto& parts = splits_[splitId];
        if (parts.empty()) parts.resize(count);
        if (idx < parts.size()) parts[idx].assign(content.begin() + 10, content.end());
        bool complete = true;
        for (auto& p : parts) if (p.empty()) { complete = false; break; }
        if (complete) {
            std::vector<uint8_t> full;
            for (auto& p : parts) full.insert(full.end(), p.begin(), p.end());
            splits_.erase(splitId);
            content = std::move(full);
        } else return;
    }
    // Channel 0 order or non-ordered: treat content as a complete Bedrock batch
    if (content.empty()) return;
    if (content[0] == ID_CONNECTED_PING) {
        std::vector<uint8_t> pong;
        pong.push_back(ID_CONNECTED_PONG);
        pong.insert(pong.end(), content.begin() + 1, content.end());
        // Send pong via caller's send (unlocked path below)
        std::lock_guard g(sendMu_);
        std::vector<uint8_t> dg;
        dg.push_back(FLAG_DATAGRAM | 0x04);
        putU24BE(dg, sendSeq_);
        dg.push_back(RELIABLE_ORDERED << 5);
        putU16BE(dg, uint16_t(pong.size() << 3));
        putU24BE(dg, messageIndex_++);
        putU24BE(dg, orderIndex_);
        dg.push_back(0);
        dg.insert(dg.end(), pong.begin(), pong.end());
        unacked_[sendSeq_] = {sendSeq_, dg, nowMs(), 0};
        sendRaw(dg.data(), dg.size());
        ++sendSeq_; ++orderIndex_;
        return;
    }
    if (content[0] == ID_CONNECTED_PONG) {
        if (content.size() >= 9) rttMs_ = int(nowMs() - int64_t(getU64BE(content.data() + 1)));
        return;
    }
    if (content[0] == ID_DISCONNECT_NOTIFICATION) {
        Log::info("RakNet: server sent disconnect notification");
        running_ = false;
        return;
    }
    // Complete Bedrock batch (starts with 0xfe) or handshake control message
    if (isOrdered) {
        ordered_[orderIdx] = std::move(content);
    } else {
        ready_.push_back(std::move(content));
        readyCv_.notify_one();
    }
}

void RakNet::flushAcks() {
    auto writeAck = [&](uint8_t flag, std::vector<uint32_t>& seqs) {
        if (seqs.empty()) return;
        std::sort(seqs.begin(), seqs.end());
        std::vector<uint8_t> b;
        b.push_back(flag);
        size_t pos = 0;
        uint16_t records = 0;
        while (pos < seqs.size()) {
            uint32_t first = seqs[pos], last = first;
            while (pos + 1 < seqs.size() && seqs[pos + 1] == last + 1) { ++pos; last = seqs[pos]; }
            if (first == last) { b.push_back(1); putU24BE(b, first); }
            else { b.push_back(0); putU24BE(b, first); putU24BE(b, last); }
            ++records;
            ++pos;
            if (b.size() > mtu_ - 20) break;
        }
        uint16_t count = std::min<uint16_t>(records, uint16_t((b.size() - 2) / 4));
        b[1] = count >> 8; b[2] = count & 0xff;
        sendRaw(b.data(), b.size());
        seqs.clear();
    };
    writeAck(FLAG_ACK, ackQueue_);
    writeAck(FLAG_NACK, nackQueue_);
    lastAckFlush_ = nowMs();
}

void RakNet::resendLost(const std::vector<uint32_t>& seqs) {
    std::lock_guard g(sendMu_);
    for (uint32_t s : seqs) {
        auto it = unacked_.find(s);
        if (it != unacked_.end()) {
            sendRaw(it->second.data.data(), it->second.data.size());
            it->second.lastSent = nowMs();
            it->second.attempts++;
        }
    }
}

void RakNet::tick() {
    lastTick_ = nowMs();
    {
        std::lock_guard g(recvMu_);
        if (nowMs() - lastAckFlush_ >= 30) flushAcks();
        if (lastPing_ == 0 || nowMs() - lastPing_ > 10000) {
            lastPing_ = nowMs();
            std::vector<uint8_t> p{ID_CONNECTED_PING};
            putU64BE(p, static_cast<uint64_t>(nowMs()));
            // Send connected ping on the same reliable channel
            {
                std::lock_guard sg(sendMu_);
                std::vector<uint8_t> dg;
                dg.push_back(FLAG_DATAGRAM | 0x04);
                putU24BE(dg, sendSeq_);
                dg.push_back(RELIABLE_ORDERED << 5);
                putU16BE(dg, uint16_t(p.size() << 3));
                putU24BE(dg, messageIndex_++);
                putU24BE(dg, orderIndex_);
                dg.push_back(0);
                dg.insert(dg.end(), p.begin(), p.end());
                unacked_[sendSeq_] = {sendSeq_, dg, nowMs(), 0};
                sendRaw(dg.data(), dg.size());
                ++sendSeq_; ++orderIndex_;
            }
        }
    }
    std::vector<uint32_t> lost;
    {
        std::lock_guard g(sendMu_);
        for (auto& [seq, d] : unacked_) {
            if (nowMs() - d.lastSent > 250 + d.attempts * 150) {
                if (d.attempts >= 12) { running_ = false; return; }
                d.lastSent = nowMs(); d.attempts++;
                sendRaw(d.data.data(), d.data.size());
            }
        }
        if (unacked_.size() > 2048) Log::warn("RakNet: unacknowledged queue large");
    }
    if (!lost.empty()) resendLost(lost);
}

void RakNet::disconnect() {
    running_ = false;
    if (recvThread_.joinable()) recvThread_.join();
    if (fd_ >= 0) { ::close(fd_); fd_ = -1; }
    {
        std::lock_guard g(recvMu_);
        readyCv_.notify_all();
    }
}

} // namespace obsidian::net
