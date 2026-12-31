#pragma once

#include "protocol/bedrock.h"

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#ifndef _WIN32
#include <netinet/in.h>
#endif

namespace obsidian::network {

enum class ConnectionState { Disconnected, Connecting, Discovering, Negotiating, AwaitingLogin, Connected, Failed };

struct NetworkStats {
    std::uint64_t packets_sent = 0;
    std::uint64_t packets_received = 0;
    std::uint64_t bytes_sent = 0;
    std::uint64_t bytes_received = 0;
    float latency_ms = 0.0f;
};

class Client {
public:
    Client();
    ~Client();
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    bool connect(const std::string& host, std::uint16_t port);
    void disconnect();
    void update(float delta_seconds);
    ConnectionState state() const { return state_; }
    const std::string& last_error() const { return last_error_; }
    const std::string& server_name() const { return server_name_; }
    const NetworkStats& stats() const { return stats_; }
    bool connected() const { return state_ == ConnectionState::Connected; }
    bool discovered() const { return state_ == ConnectionState::Discovering || state_ == ConnectionState::Negotiating ||
                                      state_ == ConnectionState::AwaitingLogin || connected(); }

private:
    bool send(const std::vector<std::uint8_t>& bytes);
    void receive();
    void fail(const std::string& reason);

    int socket_ = -1;
    sockaddr_in server_{};
    ConnectionState state_ = ConnectionState::Disconnected;
    std::string last_error_;
    std::string server_name_;
    NetworkStats stats_;
    std::uint64_t guid_ = 0;
    std::uint64_t negotiated_server_guid_ = 0;
    std::uint16_t negotiated_mtu_ = 1400;
    std::int64_t ping_time_ = 0;
    std::chrono::steady_clock::time_point connected_at_{};
    std::chrono::steady_clock::time_point ping_sent_at_{};
    std::chrono::steady_clock::time_point stage_started_{};
    std::chrono::steady_clock::time_point last_ping_{};
    float ping_interval_ = 1.0f;
    int handshake_stage_ = 0;
};

} // namespace obsidian::network
