#include "protocol/nbt.h"

#include <array>
#include <limits>

namespace obsidian::nbt {
namespace {

class Reader {
public:
    Reader(const std::uint8_t* bytes, std::size_t size) : bytes_(bytes), size_(size) {}
    bool read_u8(std::uint8_t& value) {
        if (position_ >= size_) return false;
        value = bytes_[position_++];
        return true;
    }
    bool read_u16(std::uint16_t& value) {
        std::uint8_t a = 0, b = 0;
        if (!read_u8(a) || !read_u8(b)) return false;
        value = static_cast<std::uint16_t>(a | (b << 8));
        return true;
    }
    bool read_i32(std::int32_t& value) {
        std::array<std::uint8_t, 4> bytes{};
        for (auto& byte : bytes) if (!read_u8(byte)) return false;
        value = static_cast<std::int32_t>(static_cast<std::uint32_t>(bytes[0]) |
            (static_cast<std::uint32_t>(bytes[1]) << 8) |
            (static_cast<std::uint32_t>(bytes[2]) << 16) |
            (static_cast<std::uint32_t>(bytes[3]) << 24));
        return true;
    }
    bool read_string(std::string& value) {
        std::uint16_t length = 0;
        if (!read_u16(length) || length > size_ - position_) return false;
        value.assign(reinterpret_cast<const char*>(bytes_ + position_), length);
        position_ += length;
        return true;
    }
    bool skip(std::size_t count) {
        if (count > size_ - position_) return false;
        position_ += count;
        return true;
    }
    std::size_t position() const { return position_; }
    std::size_t remaining() const { return size_ - position_; }

private:
    const std::uint8_t* bytes_ = nullptr;
    std::size_t size_ = 0;
    std::size_t position_ = 0;
};

bool skip_payload(Reader& reader, std::uint8_t type, int depth) {
    if (depth > 512) return false;
    std::int32_t count = 0;
    switch (type) {
    case 0: return true;
    case 1: return reader.skip(1);
    case 2: return reader.skip(2);
    case 3: case 5: return reader.skip(4);
    case 4: case 6: return reader.skip(8);
    case 7:
        if (!reader.read_i32(count) || count < 0) return false;
        return reader.skip(static_cast<std::size_t>(count));
    case 8: {
        std::string value;
        return reader.read_string(value);
    }
    case 9: {
        std::uint8_t element_type = 0;
        if (!reader.read_u8(element_type) || !reader.read_i32(count) || count < 0 || count > 1000000) return false;
        for (std::int32_t i = 0; i < count; ++i) if (!skip_payload(reader, element_type, depth + 1)) return false;
        return true;
    }
    case 10: {
        for (;;) {
            std::uint8_t child_type = 0;
            if (!reader.read_u8(child_type)) return false;
            if (child_type == 0) return true;
            std::string name;
            if (!reader.read_string(name) || !skip_payload(reader, child_type, depth + 1)) return false;
        }
    }
    case 11:
        if (!reader.read_i32(count) || count < 0 || count > 1000000) return false;
        return reader.skip(static_cast<std::size_t>(count) * 4);
    case 12:
        if (!reader.read_i32(count) || count < 0 || count > 1000000) return false;
        return reader.skip(static_cast<std::size_t>(count) * 8);
    default: return false;
    }
}

bool read_compound(Reader& reader, std::string* block_name) {
    for (;;) {
        std::uint8_t type = 0;
        if (!reader.read_u8(type)) return false;
        if (type == 0) return true;
        std::string name;
        if (!reader.read_string(name)) return false;
        if (type == 8 && block_name && name == "name") {
            if (!reader.read_string(*block_name)) return false;
        } else if (!skip_payload(reader, type, 0)) {
            return false;
        }
    }
}

} // namespace

BlockEntry read_block_entry(const std::uint8_t* bytes, std::size_t size) {
    if (!bytes || size == 0) return {};
    Reader reader(bytes, size);
    std::uint8_t root_type = 0;
    std::string root_name;
    if (!reader.read_u8(root_type) || root_type != 10 || !reader.read_string(root_name)) return {};
    std::string block_name;
    if (!read_compound(reader, &block_name)) return {};
    return {block_name, reader.position(), !block_name.empty()};
}

} // namespace obsidian::nbt
