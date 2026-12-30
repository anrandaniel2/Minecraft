// =============================================================================
// OBSIDIAN - UDP transport abstraction (platform boundary)
// -----------------------------------------------------------------------------
// RakNet runs over plain UDP. The client talks to the network exclusively
// through this interface so tests can drive loopback transports with fault
// injection; platform code supplies a real socket implementation.
// =============================================================================
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace obsidian::net {

struct Endpoint {
    uint32_t ip = 0;     // host byte order, 127.0.0.1 == 0x7F000001
    uint16_t port = 0;   // host byte order

    bool operator==(const Endpoint& o) const { return ip == o.ip && port == o.port; }
    std::string to_string() const {
        return std::to_string((ip >> 24) & 0xFF) + "." + std::to_string((ip >> 16) & 0xFF) +
               "." + std::to_string((ip >> 8) & 0xFF) + "." + std::to_string(ip & 0xFF) +
               ":" + std::to_string(port);
    }
};

class IUdpTransport {
public:
    // Called from poll()/background context with the payload and sender.
    using RecvFn = std::function<void(const uint8_t* data, size_t size, const Endpoint& from)>;
    virtual ~IUdpTransport() = default;

    // Bind a local port (0 = OS-assigned). Returns false when unavailable.
    virtual bool bind(const Endpoint& local) = 0;
    virtual void set_recv(RecvFn fn) = 0;
    virtual bool send_to(const uint8_t* data, size_t size, const Endpoint& to) = 0;
    virtual Endpoint local() const = 0;
};

// POSIX UDP socket implementation (Linux/Android/macOS; Winsock variant joins
// under platform/ later using the same interface).
class PosixUdpSocket : public IUdpTransport {
public:
    PosixUdpSocket() = default;
    ~PosixUdpSocket() override;

    bool bind(const Endpoint& local) override;
    void set_recv(RecvFn fn) override { recvFn_ = std::move(fn); }
    bool send_to(const uint8_t* data, size_t size, const Endpoint& to) override;
    Endpoint local() const override { return local_; }

    // Non-blocking poll: drains all currently-queued datagrams into recvFn_.
    void poll();

private:
    int fd_ = -1;
    Endpoint local_{};
    RecvFn recvFn_;
};

} // namespace obsidian::net
