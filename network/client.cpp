#include "network/client.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>

namespace obsidian::network {
namespace {
std::uint64_t make_guid() {
    const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
    return static_cast<std::uint64_t>(now) ^ 0x4f62736964616eULL;
}

std::array<std::uint8_t, 7> raknet_address(const sockaddr_in& address) {
    std::array<std::uint8_t, 7> result{};
    result[0] = 4;
    const auto* ip = reinterpret_cast<const std::uint8_t*>(&address.sin_addr.s_addr);
    for (int i = 0; i < 4; ++i) result[static_cast<std::size_t>(i) + 1] = static_cast<std::uint8_t>(~ip[i]);
    const auto port = ntohs(address.sin_port);
    result[5] = static_cast<std::uint8_t>(port >> 8);
    result[6] = static_cast<std::uint8_t>(port);
    return result;
}
} // namespace

Client::Client() : guid_(make_guid()) {}
Client::~Client() { disconnect(); }

bool Client::connect(const std::string& host, std::uint16_t port) {
    disconnect();
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* addresses = nullptr;
    const auto service = std::to_string(port);
    if (getaddrinfo(host.c_str(), service.c_str(), &hints, &addresses) != 0 || !addresses) {
        fail("Could not resolve " + host);
        return false;
    }
    std::memcpy(&server_, addresses->ai_addr, sizeof(server_));
    freeaddrinfo(addresses);
    socket_ = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (socket_ < 0 || fcntl(socket_, F_SETFL, O_NONBLOCK) < 0) {
        if (socket_ >= 0) ::close(socket_);
        socket_ = -1;
        fail("Could not create UDP socket");
        return false;
    }
    state_ = ConnectionState::Connecting;
    last_error_.clear();
    server_name_.clear();
    negotiated_server_guid_ = 0;
    negotiated_mtu_ = 1400;
    handshake_stage_ = 0;
    ping_interval_ = 1.0f;
    ping_time_ = std::chrono::steady_clock::now().time_since_epoch().count();
    connected_at_ = std::chrono::steady_clock::now();
    ping_sent_at_ = connected_at_;
    stage_started_ = connected_at_;
    last_ping_ = connected_at_ - std::chrono::seconds(2);
    return true;
}

void Client::disconnect() {
    if (socket_ >= 0) ::close(socket_);
    socket_ = -1;
    state_ = ConnectionState::Disconnected;
    handshake_stage_ = 0;
}

bool Client::send(const std::vector<std::uint8_t>& bytes) {
    if (socket_ < 0 || bytes.empty()) return false;
    const auto sent = ::sendto(socket_, bytes.data(), bytes.size(), 0,
                               reinterpret_cast<const sockaddr*>(&server_), sizeof(server_));
    if (sent < 0) return false;
    stats_.packets_sent++;
    stats_.bytes_sent += static_cast<std::uint64_t>(sent);
    return true;
}

void Client::fail(const std::string& reason) {
    last_error_ = reason;
    state_ = ConnectionState::Failed;
    if (socket_ >= 0) ::close(socket_);
    socket_ = -1;
}

void Client::receive() {
    if (socket_ < 0) return;
    std::array<std::uint8_t, 65535> buffer{};
    for (;;) {
        sockaddr_in source{};
        socklen_t source_size = sizeof(source);
        const auto count = ::recvfrom(socket_, buffer.data(), buffer.size(), 0,
                                      reinterpret_cast<sockaddr*>(&source), &source_size);
        if (count < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) return;
            fail("UDP receive failed");
            return;
        }
        if (count == 0) continue;
        ++stats_.packets_received;
        stats_.bytes_received += static_cast<std::uint64_t>(count);
        if (source.sin_family != AF_INET || source.sin_port != server_.sin_port ||
            source.sin_addr.s_addr != server_.sin_addr.s_addr) continue;
        const auto* bytes = buffer.data();
        const auto size = static_cast<std::size_t>(count);
        const auto now = std::chrono::steady_clock::now();
        if (bytes[0] == 0x1c && handshake_stage_ == 0) {
            const auto pong = protocol::decode_unconnected_pong(bytes, size);
            if (!pong || pong->ping_time != ping_time_) continue;
            server_name_ = pong->server_name;
            stats_.latency_ms = std::chrono::duration<float, std::milli>(now - ping_sent_at_).count();
            last_error_.clear();
            handshake_stage_ = 1;
            stage_started_ = now;
            state_ = ConnectionState::Negotiating;
            send(protocol::make_open_connection_request_1(11, negotiated_mtu_, guid_));
        } else if (bytes[0] == 0x06 && handshake_stage_ == 1) {
            const auto reply = protocol::decode_open_connection_reply_1(bytes, size);
            if (!reply) continue;
            if (reply->security) {
                fail("RakNet security negotiation is not implemented");
                return;
            }
            negotiated_server_guid_ = reply->server_guid;
            negotiated_mtu_ = reply->mtu;
            handshake_stage_ = 2;
            stage_started_ = now;
            state_ = ConnectionState::Negotiating;
            send(protocol::make_open_connection_request_2(guid_, negotiated_mtu_, raknet_address(server_)));
        } else if (bytes[0] == 0x08 && handshake_stage_ == 2) {
            const auto reply = protocol::decode_open_connection_reply_2(bytes, size);
            if (!reply || reply->server_guid != negotiated_server_guid_) continue;
            if (reply->security) {
                fail("RakNet security negotiation is not implemented");
                return;
            }
            handshake_stage_ = 3;
            stage_started_ = now;
            state_ = ConnectionState::AwaitingLogin;
            last_error_.clear();
        }
    }
}

void Client::update(float delta_seconds) {
    if (socket_ < 0 || state_ == ConnectionState::Failed || state_ == ConnectionState::Disconnected) return;
    delta_seconds = std::clamp(delta_seconds, 0.0f, 1.0f);
    receive();
    const auto now = std::chrono::steady_clock::now();
    if (state_ == ConnectionState::Connecting) {
        ping_interval_ += delta_seconds;
        if (ping_interval_ >= 1.0f) {
            ping_interval_ = 0.0f;
            ping_time_ = std::chrono::steady_clock::now().time_since_epoch().count();
            ping_sent_at_ = std::chrono::steady_clock::now();
            connected_at_ = ping_sent_at_;
            send(protocol::make_unconnected_ping(ping_time_, guid_));
            last_ping_ = ping_sent_at_;
        }
        if (now - last_ping_ > std::chrono::seconds(8)) fail("Server did not answer the RakNet ping");
    } else if (state_ == ConnectionState::Negotiating && now - stage_started_ > std::chrono::seconds(8)) {
        fail(handshake_stage_ == 1 ? "Server did not answer the RakNet MTU request"
                                   : "Server did not answer the RakNet connection request");
    }
}

} // namespace obsidian::network
