#include "protocol/bedrock.h"

#include <algorithm>
#include <cstring>
#include <limits>

namespace obsidian::protocol {
namespace {

void append_rak_u16(std::vector<std::uint8_t>& output, std::uint16_t value) {
    output.push_back(static_cast<std::uint8_t>(value >> 8));
    output.push_back(static_cast<std::uint8_t>(value));
}

void append_rak_u64(std::vector<std::uint8_t>& output, std::uint64_t value) {
    for (int shift = 56; shift >= 0; shift -= 8) output.push_back(static_cast<std::uint8_t>(value >> shift));
}

bool read_rak_u16(WireReader& reader, std::uint16_t& value) {
    std::uint8_t high = 0, low = 0;
    if (!reader.u8(high) || !reader.u8(low)) return false;
    value = static_cast<std::uint16_t>((high << 8) | low);
    return true;
}

bool read_rak_u32(WireReader& reader, std::uint32_t& value) {
    value = 0;
    for (int i = 0; i < 4; ++i) {
        std::uint8_t byte = 0;
        if (!reader.u8(byte)) return false;
        value = (value << 8) | byte;
    }
    return true;
}

bool read_rak_u64(WireReader& reader, std::uint64_t& value) {
    value = 0;
    for (int i = 0; i < 8; ++i) {
        std::uint8_t byte = 0;
        if (!reader.u8(byte)) return false;
        value = (value << 8) | byte;
    }
    return true;
}

bool read_magic(WireReader& reader) {
    std::array<std::uint8_t, 16> magic{};
    for (auto& byte : magic) if (!reader.u8(byte)) return false;
    return magic == kRakNetMagic;
}

} // namespace

void append_var_uint(std::vector<std::uint8_t>& output, std::uint32_t value) {
    do {
        std::uint8_t byte = value & 0x7f;
        value >>= 7;
        if (value) byte |= 0x80;
        output.push_back(byte);
    } while (value);
}

void append_var_int(std::vector<std::uint8_t>& output, std::int32_t value) {
    append_var_uint(output, (static_cast<std::uint32_t>(value) << 1) ^
                            static_cast<std::uint32_t>(value >> 31));
}
void append_u16(std::vector<std::uint8_t>& output, std::uint16_t value) {
    output.push_back(static_cast<std::uint8_t>(value));
    output.push_back(static_cast<std::uint8_t>(value >> 8));
}
void append_u32(std::vector<std::uint8_t>& output, std::uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8) output.push_back(static_cast<std::uint8_t>(value >> shift));
}
void append_u64(std::vector<std::uint8_t>& output, std::uint64_t value) {
    for (unsigned shift = 0; shift < 64; shift += 8) output.push_back(static_cast<std::uint8_t>(value >> shift));
}
void append_string(std::vector<std::uint8_t>& output, const std::string& value) {
    append_var_uint(output, static_cast<std::uint32_t>(value.size()));
    output.insert(output.end(), value.begin(), value.end());
}

bool WireReader::u8(std::uint8_t& value) {
    if (position_ >= size_) return false;
    value = bytes_[position_++];
    return true;
}
bool WireReader::u16(std::uint16_t& value) {
    std::uint8_t a = 0, b = 0;
    if (!u8(a) || !u8(b)) return false;
    value = static_cast<std::uint16_t>(a | (b << 8));
    return true;
}
bool WireReader::u32(std::uint32_t& value) {
    std::array<std::uint8_t, 4> bytes{};
    for (auto& byte : bytes) if (!u8(byte)) return false;
    value = static_cast<std::uint32_t>(bytes[0]) | (static_cast<std::uint32_t>(bytes[1]) << 8) |
            (static_cast<std::uint32_t>(bytes[2]) << 16) | (static_cast<std::uint32_t>(bytes[3]) << 24);
    return true;
}
bool WireReader::u64(std::uint64_t& value) {
    std::uint32_t low = 0, high = 0;
    if (!u32(low) || !u32(high)) return false;
    value = static_cast<std::uint64_t>(low) | (static_cast<std::uint64_t>(high) << 32);
    return true;
}
bool WireReader::var_uint(std::uint32_t& value) {
    value = 0;
    for (unsigned index = 0; index < 5; ++index) {
        std::uint8_t byte = 0;
        if (!u8(byte)) return false;
        value |= static_cast<std::uint32_t>(byte & 0x7f) << (index * 7);
        if (!(byte & 0x80)) return true;
    }
    return false;
}
bool WireReader::var_int(std::int32_t& value) {
    std::uint32_t encoded = 0;
    if (!var_uint(encoded)) return false;
    value = static_cast<std::int32_t>((encoded >> 1) ^ (0u - (encoded & 1u)));
    return true;
}
bool WireReader::string(std::string& value, std::size_t maximum) {
    std::uint32_t length = 0;
    if (!var_uint(length) || length > maximum || length > remaining()) return false;
    value.assign(reinterpret_cast<const char*>(bytes_ + position_), length);
    position_ += length;
    return true;
}
bool WireReader::bytes(std::vector<std::uint8_t>& value, std::size_t count) {
    if (count > remaining()) return false;
    value.assign(bytes_ + position_, bytes_ + position_ + count);
    position_ += count;
    return true;
}

std::vector<std::uint8_t> encode_packet(const BedrockPacket& packet, bool modern_header) {
    std::vector<std::uint8_t> output;
    if (modern_header) {
        append_var_uint(output, packet.id);
        output.push_back(packet.sender_subclient);
        output.push_back(packet.target_subclient);
    } else {
        output.push_back(static_cast<std::uint8_t>(packet.id));
    }
    output.insert(output.end(), packet.payload.begin(), packet.payload.end());
    return output;
}

std::optional<BedrockPacket> decode_packet(const std::uint8_t* bytes, std::size_t size, bool modern_header) {
    if (!bytes || size == 0) return std::nullopt;
    WireReader reader(bytes, size);
    BedrockPacket packet;
    if (modern_header) {
        if (!reader.var_uint(packet.id)) return std::nullopt;
        if (!reader.u8(packet.sender_subclient) || !reader.u8(packet.target_subclient)) return std::nullopt;
    } else {
        std::uint8_t id = 0;
        if (!reader.u8(id)) return std::nullopt;
        packet.id = id;
    }
    std::vector<std::uint8_t> payload;
    if (!reader.bytes(payload, reader.remaining())) return std::nullopt;
    packet.payload = std::move(payload);
    return packet;
}

std::vector<std::uint8_t> make_unconnected_ping(std::int64_t time, std::uint64_t guid) {
    std::vector<std::uint8_t> output{0x01};
    append_rak_u64(output, static_cast<std::uint64_t>(time));
    output.insert(output.end(), kRakNetMagic.begin(), kRakNetMagic.end());
    append_rak_u64(output, guid);
    return output;
}

std::optional<RakNetPong> decode_unconnected_pong(const std::uint8_t* bytes, std::size_t size) {
    if (!bytes || size < 1 + 8 + 8 + 16 + 2) return std::nullopt;
    WireReader reader(bytes, size);
    std::uint8_t id = 0;
    std::uint64_t time_bits = 0;
    std::uint64_t guid_bits = 0;
    if (!reader.u8(id) || id != 0x1c || !read_rak_u64(reader, time_bits) ||
        !read_rak_u64(reader, guid_bits) || !read_magic(reader)) return std::nullopt;
    std::uint16_t name_length = 0;
    if (!read_rak_u16(reader, name_length) || name_length > reader.remaining()) return std::nullopt;
    std::string name(reinterpret_cast<const char*>(reader.current()), name_length);
    return RakNetPong{static_cast<std::int64_t>(time_bits), static_cast<std::int64_t>(guid_bits), name};
}

std::vector<std::uint8_t> make_open_connection_request_1(std::uint8_t protocol, std::uint16_t mtu,
                                                          std::uint64_t guid) {
    (void)guid; // Request 1 probes MTU with padding; it does not carry a client GUID.
    std::vector<std::uint8_t> output{0x05};
    output.insert(output.end(), kRakNetMagic.begin(), kRakNetMagic.end());
    output.push_back(protocol);
    const auto padding = mtu >= 46 ? static_cast<std::size_t>(mtu - 46) : std::size_t{18};
    output.insert(output.end(), padding, 0);
    return output;
}

std::vector<std::uint8_t> make_open_connection_request_2(
    std::uint64_t guid, std::uint16_t mtu, const std::array<std::uint8_t, 7>& client_address) {
    std::vector<std::uint8_t> output{0x07};
    output.insert(output.end(), kRakNetMagic.begin(), kRakNetMagic.end());
    output.insert(output.end(), client_address.begin(), client_address.end());
    append_rak_u16(output, mtu);
    append_rak_u64(output, guid);
    return output;
}

std::optional<RakNetOpenConnectionReply1> decode_open_connection_reply_1(const std::uint8_t* bytes,
                                                                           std::size_t size) {
    if (!bytes || size < 28) return std::nullopt;
    WireReader reader(bytes, size);
    std::uint8_t id = 0, security = 0;
    RakNetOpenConnectionReply1 result;
    if (!reader.u8(id) || id != 0x06 || !read_magic(reader) ||
        !read_rak_u64(reader, result.server_guid) || !reader.u8(security) || security > 1) return std::nullopt;
    result.security = security != 0;
    if (result.security && !read_rak_u32(reader, result.cookie)) return std::nullopt;
    if (!read_rak_u16(reader, result.mtu) || result.mtu < 576 || result.mtu > 1500) return std::nullopt;
    return result;
}

std::optional<RakNetOpenConnectionReply2> decode_open_connection_reply_2(const std::uint8_t* bytes,
                                                                           std::size_t size) {
    if (!bytes || size < 35) return std::nullopt;
    WireReader reader(bytes, size);
    std::uint8_t id = 0, address_version = 0, security = 0;
    RakNetOpenConnectionReply2 result;
    if (!reader.u8(id) || id != 0x08 || !read_magic(reader) ||
        !read_rak_u64(reader, result.server_guid) || !reader.u8(address_version) || address_version != 4)
        return std::nullopt;
    result.client_address[0] = address_version;
    // Read the IPv4 address and port without aliasing the fixed-size array.
    std::array<std::uint8_t, 6> address_tail{};
    for (auto& byte : address_tail) if (!reader.u8(byte)) return std::nullopt;
    std::copy(address_tail.begin(), address_tail.end(), result.client_address.begin() + 1);
    if (!read_rak_u16(reader, result.mtu) || result.mtu < 576 || result.mtu > 1500 ||
        !reader.u8(security) || security > 1) return std::nullopt;
    result.security = security != 0;
    return result;
}

} // namespace obsidian::protocol
