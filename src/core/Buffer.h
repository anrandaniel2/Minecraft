#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <string>
#include <vector>
#include <stdexcept>
#include <span>
#include <array>

namespace obsidian {

class BufferError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Little/big endian binary reader with strict bounds checking.
class Reader {
public:
    Reader(const uint8_t* data, size_t size) : data_(data), size_(size) {}
    explicit Reader(const std::vector<uint8_t>& v) : Reader(v.data(), v.size()) {}
    explicit Reader(std::span<const uint8_t> v) : Reader(v.data(), v.size()) {}

    size_t remaining() const { return size_ - pos_; }
    size_t pos() const { return pos_; }
    void seek(size_t p) { if (p > size_) throw BufferError("seek out of range"); pos_ = p; }
    void skip(size_t n) { if (n > remaining()) throw BufferError("skip out of range"); pos_ += n; }
    const uint8_t* ptr() const { return data_ + pos_; }

    uint8_t u8() { need(1); return data_[pos_++]; }
    int8_t i8() { return static_cast<int8_t>(u8()); }
    bool boolean() { return u8() != 0; }

    uint16_t u16le() { need(2); uint16_t v; std::memcpy(&v, data_ + pos_, 2); pos_ += 2; return v; }
    uint16_t u16be() { need(2); uint16_t v; std::memcpy(&v, data_ + pos_, 2); pos_ += 2; return __builtin_bswap16(v); }
    int16_t i16le() { return static_cast<int16_t>(u16le()); }
    uint32_t u32le() { need(4); uint32_t v; std::memcpy(&v, data_ + pos_, 4); pos_ += 4; return v; }
    uint32_t u32be() { need(4); uint32_t v; std::memcpy(&v, data_ + pos_, 4); pos_ += 4; return __builtin_bswap32(v); }
    int32_t i32le() { return static_cast<int32_t>(u32le()); }
    int32_t i32be() { return static_cast<int32_t>(u32be()); }
    uint64_t u64le() { need(8); uint64_t v; std::memcpy(&v, data_ + pos_, 8); pos_ += 8; return v; }
    uint64_t u64be() { need(8); uint64_t v; std::memcpy(&v, data_ + pos_, 8); pos_ += 8; return __builtin_bswap64(v); }
    int64_t i64le() { return static_cast<int64_t>(u64le()); }
    float f32le() { uint32_t v = u32le(); float f; std::memcpy(&f, &v, 4); return f; }
    float f32be() { uint32_t v = u32be(); float f; std::memcpy(&f, &v, 4); return f; }
    double f64le() { uint64_t v = u64le(); double f; std::memcpy(&f, &v, 8); return f; }

    // Bedrock unsigned varint (LEB128, max 5 bytes for u32).
    uint32_t varu32() {
        uint32_t result = 0;
        for (int i = 0; i < 5; ++i) {
            uint8_t b = u8();
            result |= uint32_t(b & 0x7f) << (7 * i);
            if (!(b & 0x80)) return result;
        }
        throw BufferError("varuint32 too long");
    }
    uint64_t varu64() {
        uint64_t result = 0;
        for (int i = 0; i < 10; ++i) {
            uint8_t b = u8();
            result |= uint64_t(b & 0x7f) << (7 * i);
            if (!(b & 0x80)) return result;
        }
        throw BufferError("varuint64 too long");
    }
    // Bedrock signed varint uses zigzag encoding (negative values must be handled).
    int32_t vari32() {
        uint32_t z = varu32();
        return static_cast<int32_t>((z >> 1) ^ (~(z & 1) + 1));
    }
    int64_t vari64() {
        uint64_t z = varu64();
        return static_cast<int64_t>((z >> 1) ^ (~(z & 1) + 1));
    }

    std::string string() {
        uint32_t len = varu32();
        if (len > remaining()) throw BufferError("string too long");
        std::string s(reinterpret_cast<const char*>(data_ + pos_), len);
        pos_ += len;
        return s;
    }
    std::vector<uint8_t> bytes() {
        uint32_t len = varu32();
        return fixedBytes(len);
    }
    std::vector<uint8_t> fixedBytes(size_t len) {
        if (len > remaining()) throw BufferError("bytes out of range");
        std::vector<uint8_t> v(data_ + pos_, data_ + pos_ + len);
        pos_ += len;
        return v;
    }
    std::span<const uint8_t> span(size_t len) {
        if (len > remaining()) throw BufferError("span out of range");
        auto s = std::span<const uint8_t>(data_ + pos_, len);
        pos_ += len;
        return s;
    }
    std::array<uint8_t, 16> uuid() {
        need(16);
        std::array<uint8_t, 16> a;
        std::memcpy(a.data(), data_ + pos_, 16);
        pos_ += 16;
        return a;
    }
    void read(void* dst, size_t n) {
        if (n > remaining()) throw BufferError("read out of range");
        std::memcpy(dst, data_ + pos_, n);
        pos_ += n;
    }

private:
    void need(size_t n) const { if (n > remaining()) throw BufferError("unexpected end of buffer"); }
    const uint8_t* data_;
    size_t size_;
    size_t pos_ = 0;
};

class Writer {
public:
    void u8(uint8_t v) { buf_.push_back(v); }
    void i8(int8_t v) { u8(static_cast<uint8_t>(v)); }
    void boolean(bool v) { u8(v ? 1 : 0); }
    void u16le(uint16_t v) { push(&v, 2); }
    void u16be(uint16_t v) { uint16_t x = __builtin_bswap16(v); push(&x, 2); }
    void i16le(int16_t v) { u16le(static_cast<uint16_t>(v)); }
    void u32le(uint32_t v) { push(&v, 4); }
    void u32be(uint32_t v) { uint32_t x = __builtin_bswap32(v); push(&x, 4); }
    void i32le(int32_t v) { u32le(static_cast<uint32_t>(v)); }
    void i32be(int32_t v) { u32be(static_cast<uint32_t>(v)); }
    void u64le(uint64_t v) { push(&v, 8); }
    void i64le(int64_t v) { u64le(static_cast<uint64_t>(v)); }
    void f32le(float v) { uint32_t x; std::memcpy(&x, &v, 4); u32le(x); }
    void f32be(float v) { uint32_t x; std::memcpy(&x, &v, 4); u32be(x); }
    void f64le(double v) { uint64_t x; std::memcpy(&x, &v, 8); u64le(x); }

    void varu32(uint32_t v) {
        while (v >= 0x80) { u8(uint8_t((v & 0x7f) | 0x80)); v >>= 7; }
        u8(uint8_t(v));
    }
    void varu64(uint64_t v) {
        while (v >= 0x80) { u8(uint8_t((v & 0x7f) | 0x80)); v >>= 7; }
        u8(uint8_t(v));
    }
    void vari32(int32_t v) { varu32((static_cast<uint32_t>(v) << 1) ^ static_cast<uint32_t>(v >> 31)); }
    void vari64(int64_t v) { varu64((static_cast<uint64_t>(v) << 1) ^ static_cast<uint64_t>(v >> 63)); }
    void string(std::string_view s) { varu32(static_cast<uint32_t>(s.size())); raw(s.data(), s.size()); }
    void bytes(std::span<const uint8_t> v) { varu32(static_cast<uint32_t>(v.size())); raw(v.data(), v.size()); }
    void fixedBytes(const void* p, size_t n) { raw(p, n); }
    void raw(const void* p, size_t n) {
        const auto* b = static_cast<const uint8_t*>(p);
        buf_.insert(buf_.end(), b, b + n);
    }
    void uuid(const std::array<uint8_t, 16>& u) { raw(u.data(), 16); }
    void reserve(size_t n) { buf_.reserve(buf_.size() + n); }

    std::vector<uint8_t>& data() { return buf_; }
    const std::vector<uint8_t>& data() const { return buf_; }
    std::vector<uint8_t> take() { return std::move(buf_); }

private:
    void push(const void* p, size_t n) { raw(p, n); }
    std::vector<uint8_t> buf_;
};

inline void appendVarInt(std::vector<uint8_t>& out, uint32_t v) {
    Writer w; w.varu32(v);
    out.insert(out.end(), w.data().begin(), w.data().end());
}

} // namespace obsidian
