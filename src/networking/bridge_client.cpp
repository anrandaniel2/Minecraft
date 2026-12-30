#include "bridge_client.hpp"

#include "../engine/core/log.hpp"
#include "../engine/core/json.hpp"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace obsidian {

std::vector<uint8_t> encode_bridge_frame(const BridgeEvent& event) {
    JsonValue root = JsonValue::object();
    root.set("kind", JsonValue(event.kind));
    if (event.payload.is_object()) {
        for (const auto& [k, v] : event.payload.as_object()) root.set(k, v);
    }
    std::string text = root.dump();
    std::vector<uint8_t> out;
    uint32_t len = static_cast<uint32_t>(text.size());
    out.push_back(static_cast<uint8_t>((len >> 24) & 0xFF));
    out.push_back(static_cast<uint8_t>((len >> 16) & 0xFF));
    out.push_back(static_cast<uint8_t>((len >> 8) & 0xFF));
    out.push_back(static_cast<uint8_t>(len & 0xFF));
    out.insert(out.end(), text.begin(), text.end());
    return out;
}

std::vector<BridgeEvent> extract_bridge_frames(std::vector<uint8_t>& buffer, size_t& dropped) {
    std::vector<BridgeEvent> out;
    size_t offset = 0;
    while (buffer.size() - offset >= 4) {
        uint32_t len = (static_cast<uint32_t>(buffer[offset]) << 24) |
                       (static_cast<uint32_t>(buffer[offset + 1]) << 16) |
                       (static_cast<uint32_t>(buffer[offset + 2]) << 8) |
                       static_cast<uint32_t>(buffer[offset + 3]);
        if (len > (16u << 20)) { // sanity bound: drop corrupt stream head
            ++dropped;
            buffer.erase(buffer.begin(), buffer.begin() + static_cast<long>(offset) + 4);
            offset = 0;
            continue;
        }
        if (buffer.size() - offset - 4 < len) break; // partial frame: wait
        std::string text(reinterpret_cast<const char*>(buffer.data() + offset + 4), len);
        std::string error;
        auto parsed = parse_json(text, &error);
        if (parsed && parsed->is_object()) {
            BridgeEvent event;
            const JsonValue* kind = parsed->find("kind");
            event.kind = kind ? kind->as_string() : std::string{};
            JsonValue payload = JsonValue::object();
            for (const auto& [k, v] : parsed->as_object())
                if (k != "kind") payload.set(k, v);
            event.payload = std::move(payload);
            out.push_back(std::move(event));
        } else {
            ++dropped;
        }
        offset += 4 + len;
    }
    buffer.erase(buffer.begin(), buffer.begin() + static_cast<long>(offset));
    return out;
}

BridgeClient::~BridgeClient() { close(); }

bool BridgeClient::connect(const std::string& host, uint16_t port) {
    close();
#if defined(_WIN32)
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;
#endif
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* result = nullptr;
    std::string port_text = std::to_string(port);
    if (getaddrinfo(host.c_str(), port_text.c_str(), &hints, &result) != 0) {
        LOG_WARN("bridge: getaddrinfo failed for " + host);
        return false;
    }
    int fd = -1;
    for (addrinfo* rp = result; rp; rp = rp->ai_next) {
        fd = static_cast<int>(socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol));
        if (fd < 0) continue;
#if defined(_WIN32)
        if (connect(fd, rp->ai_addr, static_cast<int>(rp->ai_addrlen)) == 0) break;
#else
        if (::connect(fd, rp->ai_addr, rp->ai_addrlen) == 0) break;
#endif
#if !defined(_WIN32)
        ::close(fd);
#else
        closesocket(fd);
#endif
        fd = -1;
    }
    freeaddrinfo(result);
    if (fd < 0) {
        LOG_WARN("bridge: could not connect to Go core at " + host + ":" + port_text);
        return false;
    }
    fd_ = fd;
    socket_open_ = true;
    LOG_INFO("bridge: connected to Go core at " + host + ":" + port_text);
    return true;
}

void BridgeClient::close() {
    if (fd_ >= 0) {
#if defined(_WIN32)
        closesocket(static_cast<SOCKET>(fd_));
#else
        ::close(static_cast<int>(fd_));
#endif
        fd_ = -1;
    }
    socket_open_ = false;
    recv_buffer_.clear();
}

bool BridgeClient::send_event(const BridgeEvent& event) {
    if (!socket_open_ || fd_ < 0) return false;
    std::vector<uint8_t> frame = encode_bridge_frame(event);
    size_t sent = 0;
    while (sent < frame.size()) {
#if defined(_WIN32)
        int n = send(static_cast<SOCKET>(fd_),
                     reinterpret_cast<const char*>(frame.data() + sent),
                     static_cast<int>(frame.size() - sent), 0);
#else
        ssize_t n = ::send(static_cast<int>(fd_), frame.data() + sent, frame.size() - sent, 0);
#endif
        if (n <= 0) { socket_open_ = false; return false; }
        sent += static_cast<size_t>(n);
    }
    return true;
}

std::vector<BridgeEvent> BridgeClient::poll_events() {
    if (!socket_open_ || fd_ < 0) return {};
    fd_set read_set;
    FD_ZERO(&read_set);
#if defined(_WIN32)
    FD_SET(static_cast<SOCKET>(fd_), &read_set);
    timeval timeout{0, 0};
    int ready = select(0, &read_set, nullptr, nullptr, &timeout);
#else
    FD_SET(static_cast<int>(fd_), &read_set);
    timeval timeout{0, 0};
    int ready = select(static_cast<int>(fd_) + 1, &read_set, nullptr, nullptr, &timeout);
#endif
    if (ready > 0) {
        uint8_t chunk[8192];
#if defined(_WIN32)
        int n = recv(static_cast<SOCKET>(fd_), reinterpret_cast<char*>(chunk), sizeof(chunk), 0);
#else
        ssize_t n = ::recv(static_cast<int>(fd_), chunk, sizeof(chunk), 0);
#endif
        if (n > 0) {
            recv_buffer_.insert(recv_buffer_.end(), chunk, chunk + n);
        } else if (n == 0) {
            socket_open_ = false;
        } else {
            socket_open_ = false;
        }
    }
    size_t dropped = 0;
    auto events = extract_bridge_frames(recv_buffer_, dropped);
    dropped_ += dropped;
    return events;
}

} // namespace obsidian
