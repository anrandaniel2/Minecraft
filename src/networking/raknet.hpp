#pragma once
// RakNet offline-connection handshake structs (the part of RakNet needed
// to reach a Bedrock server / NetherNet endpoint before the encrypted
// session; full reliability/ACK resend lives in the Go core transport,
// see docs/NETWORKING.md). Struct layouts follow the public RakNet
// offline message formats.
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "byte_buffer.hpp"

namespace obsidian {

// 00 FF FF 00 FE FE FE FE FD FD FD FD 12 34 56 78
inline constexpr std::array<uint8_t, 16> kRakNetMagic = {0x00, 0xFF, 0xFF, 0x00, 0xFE, 0xFE,
                                                         0xFE, 0xFE, 0xFD, 0xFD, 0xFD, 0xFD,
                                                         0x12, 0x34, 0x56, 0x78};

namespace raknet_id {
inline constexpr uint8_t kUnconnectedPing = 0x01;
inline constexpr uint8_t kUnconnectedPong = 0x1C;
inline constexpr uint8_t kOpenConnectionRequest1 = 0x05;
inline constexpr uint8_t kOpenConnectionReply1 = 0x06;
inline constexpr uint8_t kOpenConnectionRequest2 = 0x07;
inline constexpr uint8_t kOpenConnectionReply2 = 0x08;
inline constexpr uint8_t kNewIncomingConnection = 0x13;
inline constexpr uint8_t kConnectedPing = 0x00;
} // namespace raknet_id

struct RakNetAddress {
    uint8_t family = 4; // AF_INET
    std::array<uint8_t, 4> ipv4{};
    uint16_t port = 0; // big-endian on the wire
};

// Offline ping: id, int64 BE timestamp, magic, int64 BE client GUID.
std::vector<uint8_t> encode_offline_ping(int64_t timestamp_ms, int64_t client_guid);
struct OfflinePong {
    int64_t timestamp_ms = 0;
    int64_t server_guid = 0;
    std::string server_name; // Bedrock MOTD string
};
std::optional<OfflinePong> decode_offline_pong(const uint8_t* data, size_t size);

// Open-connection request 1: id, magic, protocol version, zero padding to MTU.
std::vector<uint8_t> encode_open_connection_request1(uint8_t protocol_version, size_t mtu);
// Request 2: id, magic, server address (7 bytes: family, 4x ip, port BE),
// MTU (int16 BE), int64 BE client GUID.
std::vector<uint8_t> encode_open_connection_request2(const RakNetAddress& server_address,
                                                     uint16_t mtu, int64_t client_guid);
struct OpenConnectionReply1 {
    int64_t server_guid = 0;
    bool use_security = false;
    uint16_t mtu = 0;
};
std::optional<OpenConnectionReply1> decode_open_connection_reply1(const uint8_t* data,
                                                                  size_t size);
struct OpenConnectionReply2 {
    int64_t server_guid = 0;
    RakNetAddress client_address;
    uint8_t mtu = 0;
    bool encryption_enabled = false;
};
std::optional<OpenConnectionReply2> decode_open_connection_reply2(const uint8_t* data,
                                                                  size_t size);

bool raknet_magic_matches(const uint8_t* data, size_t offset, size_t size);

// Connected-frame header for an unreceipted (reliability 0) payload:
// splits bit, if payload needs it this foundation layer only encodes the
// no-split form and reports oversize payloads to the caller.
std::vector<uint8_t> encode_connected_frame_unreceipted(const uint8_t* payload, size_t size,
                                                        uint32_t& sequence_out);
bool encode_connected_frame_unreceipted_checked(const uint8_t* payload, size_t size,
                                                uint16_t mtu, uint32_t& sequence_out,
                                                std::vector<uint8_t>& out);

} // namespace obsidian
