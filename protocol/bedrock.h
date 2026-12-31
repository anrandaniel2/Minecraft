#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace obsidian::protocol {

inline constexpr std::array<std::uint8_t, 16> kRakNetMagic{
    0x00, 0xff, 0xff, 0x00, 0xfe, 0xfe, 0xfe, 0xfe,
    0xfd, 0xfd, 0xfd, 0xfd, 0x12, 0x34, 0x56, 0x78};

struct BedrockPacket {
    std::uint32_t id = 0;
    std::uint8_t sender_subclient = 0;
    std::uint8_t target_subclient = 0;
    std::vector<std::uint8_t> payload;
};

struct RakNetPong {
    std::int64_t ping_time = 0;
    std::int64_t server_guid = 0;
    std::string server_name;
};

struct RakNetOpenConnectionReply1 {
    std::uint64_t server_guid = 0;
    bool security = false;
    std::uint32_t cookie = 0;
    std::uint16_t mtu = 0;
};

struct RakNetOpenConnectionReply2 {
    std::uint64_t server_guid = 0;
    std::array<std::uint8_t, 7> client_address{};
    std::uint16_t mtu = 0;
    bool security = false;
};

void append_var_uint(std::vector<std::uint8_t>& output, std::uint32_t value);
void append_var_int(std::vector<std::uint8_t>& output, std::int32_t value);
void append_u16(std::vector<std::uint8_t>& output, std::uint16_t value);
void append_u32(std::vector<std::uint8_t>& output, std::uint32_t value);
void append_u64(std::vector<std::uint8_t>& output, std::uint64_t value);
void append_string(std::vector<std::uint8_t>& output, const std::string& value);

class WireReader {
public:
    WireReader(const std::uint8_t* bytes, std::size_t size) : bytes_(bytes), size_(size) {}
    bool u8(std::uint8_t& value);
    bool u16(std::uint16_t& value);
    bool u32(std::uint32_t& value);
    bool u64(std::uint64_t& value);
    bool var_uint(std::uint32_t& value);
    bool var_int(std::int32_t& value);
    bool string(std::string& value, std::size_t maximum = 1024 * 1024);
    bool bytes(std::vector<std::uint8_t>& value, std::size_t count);
    std::size_t position() const { return position_; }
    std::size_t remaining() const { return size_ - position_; }
    const std::uint8_t* current() const { return bytes_ + position_; }
private:
    const std::uint8_t* bytes_ = nullptr;
    std::size_t size_ = 0;
    std::size_t position_ = 0;
};

std::vector<std::uint8_t> encode_packet(const BedrockPacket& packet, bool modern_header = true);
std::optional<BedrockPacket> decode_packet(const std::uint8_t* bytes, std::size_t size,
                                           bool modern_header = true);
std::vector<std::uint8_t> make_unconnected_ping(std::int64_t time, std::uint64_t guid);
std::optional<RakNetPong> decode_unconnected_pong(const std::uint8_t* bytes, std::size_t size);
std::vector<std::uint8_t> make_open_connection_request_1(std::uint8_t protocol, std::uint16_t mtu,
                                                          std::uint64_t guid = 0);
std::vector<std::uint8_t> make_open_connection_request_2(std::uint64_t guid, std::uint16_t mtu,
                                                          const std::array<std::uint8_t, 7>& client_address);
std::optional<RakNetOpenConnectionReply1> decode_open_connection_reply_1(const std::uint8_t* bytes,
                                                                           std::size_t size);
std::optional<RakNetOpenConnectionReply2> decode_open_connection_reply_2(const std::uint8_t* bytes,
                                                                           std::size_t size);

} // namespace obsidian::protocol
