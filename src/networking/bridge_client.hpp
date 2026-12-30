#pragma once
// Native C++ client for the local-socket bridge to the Go networking
// core. Wire framing: 4-byte big-endian length + one UTF-8 JSON object
// {"kind": "...", ...fields}. The same framing functions are used by the
// tests so the contract is verified without a live core.
#include <cstdint>
#include <string>
#include <vector>

#include "session.hpp"

namespace obsidian {

// Encodes one bridge event into a length-prefixed frame.
std::vector<uint8_t> encode_bridge_frame(const BridgeEvent& event);
// Extracts all complete frames from `buffer`, leaving any partial tail
// in place. Malformed frames are dropped and counted in `dropped`.
std::vector<BridgeEvent> extract_bridge_frames(std::vector<uint8_t>& buffer, size_t& dropped);

class BridgeClient final : public IEventTransport {
public:
    BridgeClient() = default;
    ~BridgeClient() override;
    BridgeClient(const BridgeClient&) = delete;
    BridgeClient& operator=(const BridgeClient&) = delete;

    // Connects over TCP loopback (host may be a hostname or IP). Returns
    // false when the core is unreachable; the caller decides retry.
    bool connect(const std::string& host, uint16_t port);
    void close();
    bool send_event(const BridgeEvent& event) override;
    std::vector<BridgeEvent> poll_events() override;
    bool connected() const override { return socket_open_; }
    size_t dropped_frames() const { return dropped_; }

private:
    intptr_t fd_ = -1;
    bool socket_open_ = false;
    std::vector<uint8_t> recv_buffer_;
    size_t dropped_ = 0;
};

} // namespace obsidian
