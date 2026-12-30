// =============================================================================
// OBSIDIAN - RakNet offline protocol messages (client side)
// -----------------------------------------------------------------------------
// Handshake and connection messages exactly as they appear on the wire
// (big-endian fields, 16-byte magic sequence). Behaviorally matched to the
// RakNet v10/v11 protocol used by Minecraft Bedrock, reimplemented natively.
// =============================================================================
#pragma once

#include "engine/core/encoding/byte_stream.h"
#include <cstdint>
#include <string>

namespace obsidian::net::raknet {

using obsidian::encoding::ByteWriter;
using obsidian::encoding::ByteReader;

// Big-endian 24-bit helpers (RakNet sequence numbers wrap at 2^24).
inline void write_u24(ByteWriter& w, uint32_t v) {
    w.u8((uint8_t)((v >> 16) & 0xFF));
    w.u8((uint8_t)((v >> 8) & 0xFF));
    w.u8((uint8_t)(v & 0xFF));
}
inline uint32_t read_u24(ByteReader& r) {
    return ((uint32_t)r.u8() << 16) | ((uint32_t)r.u8() << 8) | r.u8();
}

// Message identifiers (RakNet offline/connection phase).
enum MessageId : uint8_t {
    IDConnectedPing                  = 0x00,
    IDUnconnectedPing                = 0x01,
    IDUnconnectedPingOpenConnections = 0x02,
    IDConnectedPong                  = 0x03,
    IDDetectLostConnections          = 0x04,
    IDOpenConnectionRequest1         = 0x05,
    IDOpenConnectionReply1           = 0x06,
    IDOpenConnectionRequest2         = 0x07,
    IDOpenConnectionReply2           = 0x08,
    IDConnectionRequest              = 0x09,
    IDConnectionRequestAccepted      = 0x10,
    IDNewIncomingConnection          = 0x13,
    IDDisconnectNotification         = 0x15,
    IDIncompatibleProtocolVersion    = 0x19,
    IDUnconnectedPong                = 0x1c,
};

// Minecraft-specific RakNet protocol version.
constexpr uint8_t kRakProtocolVersion = 11;

// The 16-byte magic found in every unconnected message.
inline const uint8_t* magic() {
    static const uint8_t m[16] = {0x00, 0xff, 0xff, 0x00, 0xfe, 0xfe, 0xfe, 0xfe,
                                  0xfd, 0xfd, 0xfd, 0xfd, 0x12, 0x34, 0x56, 0x78};
    return m;
}

// --- Offline (unconnected) messages -----------------------------------------

// UnconnectedPing: | 0x01 | time u64 BE | magic | clientGUID u64 BE |
inline void write_unconnected_ping(ByteWriter& w, uint64_t timeMs, uint64_t clientGuid) {
    w.u8(IDUnconnectedPing);
    w.u64(timeMs);
    w.bytes(magic(), 16);
    w.u64(clientGuid);
}

// UnconnectedPong: | 0x1c | time u64 BE | serverGUID u64 BE | magic |
//                  | dataLen u16 BE | data |
inline void write_unconnected_pong(ByteWriter& w, uint64_t timeMs, uint64_t serverGuid,
                                   const std::string& data) {
    w.u8(IDUnconnectedPong);
    w.u64(timeMs);
    w.u64(serverGuid);
    w.bytes(magic(), 16);
    w.u16((uint16_t)data.size());
    w.bytes(data.data(), data.size());
}

struct UnconnectedPong {
    uint64_t timeMs = 0;
    uint64_t serverGuid = 0;
    std::string data; // MOTD / advertisement string
};

// Parses everything after the 0x1c id byte.
inline bool parse_unconnected_pong(const uint8_t* data, size_t size, UnconnectedPong& out) {
    if (size < 32) return false;
    ByteReader r(data, size);
    out.timeMs = r.u64();
    out.serverGuid = r.u64();
    const uint8_t* m = magic();
    for (int i = 0; i < 16; ++i)
        if (r.u8() != m[i]) return false;
    uint16_t len = r.u16();
    if (r.remaining() < len) return false;
    out.data.resize(len);
    r.read(out.data.data(), len);
    return true;
}

// --- Connection phase --------------------------------------------------------

// Address encoding: family byte 4 = IPv4 (port written bitwise-inverted
// big-endian, then 4 ip bytes), family byte 6 = IPv6.
inline void write_address(ByteWriter& w, const uint8_t* ipv4, uint16_t port) {
    w.u8(4);
    w.u8((uint8_t)(~port & 0xFF));
    w.u8((uint8_t)((port >> 8) & 0xFF));
    w.bytes(ipv4, 4);
}

// OpenConnectionRequest1: | 0x05 | magic | protocol u8 | zero padding to MTU.
inline void write_open_connection_request_1(ByteWriter& w, uint16_t mtu) {
    w.u8(IDOpenConnectionRequest1);
    w.bytes(magic(), 16);
    w.u8(kRakProtocolVersion);
    // Pad so the UDP datagram is mtu bytes total (IP+UDP headers = 28).
    size_t target = (size_t)(mtu > 46 ? mtu - 46 : 18);
    size_t written = 18;
    while (written++ < target) w.u8(0);
}

struct OpenConnectionReply1 {
    uint64_t serverGuid = 0;
    bool hasSecurity = false;
    uint32_t cookie = 0;
    uint16_t mtu = 0;
};

// Parses everything after the 0x06 id byte.
inline bool parse_open_connection_reply_1(const uint8_t* data, size_t size,
                                          OpenConnectionReply1& out) {
    if (size < 25) return false;
    ByteReader r(data, size);
    out.serverGuid = r.u64();
    const uint8_t* m = magic();
    for (int i = 0; i < 16; ++i)
        if (r.u8() != m[i]) return false;
    out.hasSecurity = r.u8() != 0;
    if (out.hasSecurity) out.cookie = r.u32();
    out.mtu = r.u16();
    return true;
}

// OpenConnectionRequest2: | 0x07 | magic | serverAddr | mtu u16 BE |
//                         | clientGUID u64 BE |
inline void write_open_connection_request_2(ByteWriter& w, const uint8_t* serverIp4,
                                            uint16_t serverPort, uint16_t mtu,
                                            uint64_t clientGuid) {
    w.u8(IDOpenConnectionRequest2);
    w.bytes(magic(), 16);
    write_address(w, serverIp4, serverPort);
    w.u16(mtu);
    w.u64(clientGuid);
}

struct OpenConnectionReply2 {
    uint64_t serverGuid = 0;
    uint16_t mtu = 0;
};

// Parses everything after the 0x08 id byte (server GUID, magic, client addr).
inline bool parse_open_connection_reply_2(const uint8_t* data, size_t size,
                                          OpenConnectionReply2& out) {
    if (size < 25) return false;
    ByteReader r(data, size);
    out.serverGuid = r.u64();
    const uint8_t* m = magic();
    for (int i = 0; i < 16; ++i)
        if (r.u8() != m[i]) return false;
    uint8_t family = r.u8();
    r.skip(family == 4 ? 6 : 20); // rest of the address tuple
    out.mtu = r.u16();
    return true;
}

// ConnectionRequest: | 0x09 | clientGUID u64 BE | requestTime u64 BE |
inline void write_connection_request(ByteWriter& w, uint64_t clientGuid, uint64_t timeMs) {
    w.u8(IDConnectionRequest);
    w.u64(clientGuid);
    w.u64(timeMs);
}

// ConnectionRequestAccepted: | 0x10 | clientAddr | systemIndex u16 BE |
//   | 20 system addrs | requestTime u64 BE | pongTime u64 BE |
inline void write_connection_request_accepted(ByteWriter& w, const uint8_t* clientIp4,
                                              uint16_t clientPort, uint64_t requestTime,
                                              uint64_t pongTime) {
    w.u8(IDConnectionRequestAccepted);
    write_address(w, clientIp4, clientPort);
    w.u16(0); // system index
    for (int i = 0; i < 20; ++i) write_address(w, clientIp4, clientPort);
    w.u64(requestTime);
    w.u64(pongTime);
}

// NewIncomingConnection (client -> server): | 0x13 | serverAddr |
//   | 20 system addrs | requestTime u64 BE | pongTime u64 BE |
inline void write_new_incoming_connection(ByteWriter& w, const uint8_t* serverIp4,
                                          uint16_t serverPort, uint64_t pingTime,
                                          uint64_t pongTime) {
    w.u8(IDNewIncomingConnection);
    write_address(w, serverIp4, serverPort);
    for (int i = 0; i < 20; ++i) write_address(w, serverIp4, serverPort);
    w.u64(pingTime);
    w.u64(pongTime);
}

// ConnectedPing/Pong: | id | time u64 BE |
inline void write_connected_ping(ByteWriter& w, uint64_t timeMs) {
    w.u8(IDConnectedPing);
    w.u64(timeMs);
}
inline void write_connected_pong(ByteWriter& w, uint64_t pingTime, uint64_t pongTime) {
    w.u8(IDConnectedPong);
    w.u64(pingTime);
    w.u64(pongTime);
}

// IncompatibleProtocolVersion: | 0x19 | protocol u8 | magic | serverGUID u64 BE |
struct IncompatibleProtocol {
    uint8_t protocol = 0;
    uint64_t serverGuid = 0;
};
inline bool parse_incompatible_protocol(const uint8_t* data, size_t size,
                                        IncompatibleProtocol& out) {
    if (size < 25) return false;
    ByteReader r(data, size);
    out.protocol = r.u8();
    const uint8_t* m = magic();
    for (int i = 0; i < 16; ++i)
        if (r.u8() != m[i]) return false;
    out.serverGuid = r.u64();
    return true;
}

// DisconnectNotification: | 0x15 |
inline void write_disconnect(ByteWriter& w) { w.u8(IDDisconnectNotification); }

} // namespace obsidian::net::raknet
