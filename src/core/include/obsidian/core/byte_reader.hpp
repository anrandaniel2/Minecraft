// Bounds-checked little/big-endian and Bedrock varint reader.
// Every read validates remaining length before touching memory, so malformed
// network input can only produce a DecodeError, never an out-of-range access.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

namespace obsidian {

class DecodeError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class ByteReader {
public:
    explicit ByteReader(std::span<const std::uint8_t> data) noexcept : data_(data) {}

    [[nodiscard]] std::size_t remaining() const noexcept { return data_.size() - pos_; }
    [[nodiscard]] std::size_t position() const noexcept { return pos_; }
    [[nodiscard]] bool empty() const noexcept { return remaining() == 0; }

    std::uint8_t u8() {
        require(1);
        return data_[pos_++];
    }

    std::uint16_t u16le() {
        require(2);
        const std::uint16_t v = static_cast<std::uint16_t>(data_[pos_] | (data_[pos_ + 1] << 8));
        pos_ += 2;
        return v;
    }

    std::uint16_t u16be() {
        require(2);
        const std::uint16_t v = static_cast<std::uint16_t>((data_[pos_] << 8) | data_[pos_ + 1]);
        pos_ += 2;
        return v;
    }

    std::uint32_t u32le() {
        require(4);
        const std::uint32_t v = static_cast<std::uint32_t>(data_[pos_]) |
                                (static_cast<std::uint32_t>(data_[pos_ + 1]) << 8) |
                                (static_cast<std::uint32_t>(data_[pos_ + 2]) << 16) |
                                (static_cast<std::uint32_t>(data_[pos_ + 3]) << 24);
        pos_ += 4;
        return v;
    }

    std::uint32_t u32be() {
        require(4);
        const std::uint32_t v = (static_cast<std::uint32_t>(data_[pos_]) << 24) |
                                (static_cast<std::uint32_t>(data_[pos_ + 1]) << 16) |
                                (static_cast<std::uint32_t>(data_[pos_ + 2]) << 8) |
                                static_cast<std::uint32_t>(data_[pos_ + 3]);
        pos_ += 4;
        return v;
    }

    // Unsigned LEB128 with the canonical-length rule used by Bedrock: at most 5 bytes
    // for 32-bit values. Overlong encodings are rejected.
    std::uint32_t varuint32() {
        std::uint32_t result = 0;
        for (unsigned shift = 0; shift < 35; shift += 7) {
            const std::uint8_t b = u8();
            result |= static_cast<std::uint32_t>(b & 0x7f) << shift;
            if ((b & 0x80) == 0) {
                if (shift == 28 && (b & 0x70) != 0) {
                    throw DecodeError("varuint32 exceeds 32 bits");
                }
                return result;
            }
        }
        throw DecodeError("varuint32 is too long");
    }

    std::uint64_t varuint64() {
        std::uint64_t result = 0;
        for (unsigned shift = 0; shift < 70; shift += 7) {
            const std::uint8_t b = u8();
            result |= static_cast<std::uint64_t>(b & 0x7f) << shift;
            if ((b & 0x80) == 0) {
                return result;
            }
        }
        throw DecodeError("varuint64 is too long");
    }

    // ZigZag-encoded signed 32-bit varint.
    std::int32_t varint32() {
        const std::uint32_t u = varuint32();
        return static_cast<std::int32_t>((u >> 1) ^ (~(u & 1) + 1));
    }

    // Length-prefixed UTF-8 string, length as unsigned varint32.
    std::string_view string_view() {
        const std::uint32_t len = varuint32();
        return std::string_view(reinterpret_cast<const char*>(bytes(len).data()), len);
    }

    std::span<const std::uint8_t> bytes(std::size_t count) {
        require(count);
        auto out = data_.subspan(pos_, count);
        pos_ += count;
        return out;
    }

    void skip(std::size_t count) { (void)bytes(count); }

private:
    void require(std::size_t count) const {
        if (count > remaining()) {
            throw DecodeError("unexpected end of input");
        }
    }

    std::span<const std::uint8_t> data_;
    std::size_t pos_ = 0;
};

}  // namespace obsidian
