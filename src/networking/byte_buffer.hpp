#pragma once
// Bounds-checked binary reader/writer for RakNet and bridge framing.
// Two integer flavours coexist in Bedrock traffic and must not be mixed:
//   * unsigned LEB128 varuint (RakNet GUIDs, lengths on the wire)
//   * zigzag VarInt32 (Bedrock packet fields)
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace obsidian {

class ByteWriter {
public:
    void u8(uint8_t v) { data_.push_back(v); }
    void i16le(int16_t v) {
        u8(static_cast<uint8_t>(v & 0xFF));
        u8(static_cast<uint8_t>((v >> 8) & 0xFF));
    }
    void i32le(int32_t v) {
        uint32_t u = static_cast<uint32_t>(v);
        for (int i = 0; i < 4; ++i) u8(static_cast<uint8_t>((u >> (8 * i)) & 0xFF));
    }
    void i64le(int64_t v) {
        uint64_t u = static_cast<uint64_t>(v);
        for (int i = 0; i < 8; ++i) u8(static_cast<uint8_t>((u >> (8 * i)) & 0xFF));
    }
    void i64be(int64_t v) {
        uint64_t u = static_cast<uint64_t>(v);
        for (int i = 7; i >= 0; --i) u8(static_cast<uint8_t>((u >> (8 * i)) & 0xFF));
    }
    void f32le(float v) {
        uint32_t bits;
        std::memcpy(&bits, &v, 4);
        i32le(static_cast<int32_t>(bits));
    }
    void bytes(const uint8_t* p, size_t n) { data_.insert(data_.end(), p, p + n); }
    void bytes(const std::vector<uint8_t>& v) { bytes(v.data(), v.size()); }
    void string_bytes(const std::string& s) {
        bytes(reinterpret_cast<const uint8_t*>(s.data()), s.size());
    }
    void varuint(uint64_t v) {
        do {
            uint8_t byte = static_cast<uint8_t>(v & 0x7F);
            v >>= 7;
            if (v) byte |= 0x80;
            u8(byte);
        } while (v);
    }
    void var_i32(int32_t v) {
        uint32_t encoded = (static_cast<uint32_t>(v) << 1) ^
                           static_cast<uint32_t>(v >> 31);
        varuint(encoded);
    }
    void bool_byte(bool v) { u8(v ? 1 : 0); }
    const std::vector<uint8_t>& data() const { return data_; }
    std::vector<uint8_t>& data() { return data_; }
    size_t size() const { return data_.size(); }
    void clear() { data_.clear(); }
    uint8_t* mutable_data_at(size_t offset) { return data_.data() + offset; }

private:
    std::vector<uint8_t> data_;
};

class ByteReader {
public:
    ByteReader(const uint8_t* data, size_t size) : data_(data), size_(size) {}
    explicit ByteReader(const std::vector<uint8_t>& bytes) : ByteReader(bytes.data(), bytes.size()) {}

    bool ok() const { return ok_; }
    size_t position() const { return pos_; }
    size_t remaining() const { return size_ - pos_; }
    bool at_end() const { return pos_ >= size_; }
    void seek(size_t pos) { pos_ = pos <= size_ ? pos : size_; }

    uint8_t u8() {
        if (pos_ >= size_) { ok_ = false; return 0; }
        return data_[pos_++];
    }
    int16_t i16le() {
        uint16_t lo = u8(), hi = u8();
        return static_cast<int16_t>(lo | (hi << 8));
    }
    int32_t i32le() {
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) v |= static_cast<uint32_t>(u8()) << (8 * i);
        return static_cast<int32_t>(v);
    }
    int64_t i64le() {
        uint64_t v = 0;
        for (int i = 0; i < 8; ++i) v |= static_cast<uint64_t>(u8()) << (8 * i);
        return static_cast<int64_t>(v);
    }
    int64_t i64be() {
        uint64_t v = 0;
        for (int i = 0; i < 8; ++i) v = (v << 8) | u8();
        return static_cast<int64_t>(v);
    }
    float f32le() {
        uint32_t bits = static_cast<uint32_t>(i32le());
        float v;
        std::memcpy(&v, &bits, 4);
        return v;
    }
    bool read_bytes(size_t n, const uint8_t*& out) {
        if (pos_ + n > size_) { ok_ = false; out = nullptr; return false; }
        out = data_ + pos_;
        pos_ += n;
        return true;
    }
    void skip(size_t n) {
        if (pos_ + n > size_) { ok_ = false; pos_ = size_; return; }
        pos_ += n;
    }
    uint64_t varuint() {
        uint64_t value = 0;
        for (int i = 0; i < 10; ++i) {
            if (pos_ >= size_) { ok_ = false; return 0; }
            uint8_t byte = data_[pos_++];
            value |= static_cast<uint64_t>(byte & 0x7F) << (i * 7);
            if ((byte & 0x80) == 0) return value;
        }
        ok_ = false;
        return 0;
    }
    int32_t var_i32() {
        uint32_t encoded = 0;
        for (int i = 0; i < 5; ++i) {
            if (pos_ >= size_) { ok_ = false; return 0; }
            uint8_t byte = data_[pos_++];
            encoded |= static_cast<uint32_t>(byte & 0x7F) << (i * 7);
            if ((byte & 0x80) == 0)
                return static_cast<int32_t>(encoded >> 1) ^
                       -static_cast<int32_t>(encoded & 1u);
        }
        ok_ = false;
        return 0;
    }

private:
    const uint8_t* data_;
    size_t size_;
    size_t pos_ = 0;
    bool ok_ = true;
};

} // namespace obsidian
