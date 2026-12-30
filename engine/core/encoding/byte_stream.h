// =============================================================================
// OBSIDIAN - Binary stream primitives (little-endian)
// -----------------------------------------------------------------------------
// Used everywhere bytes are read from / written to the Bedrock protocol and to
// chunk data buffers. Endianness is handled explicitly so the engine behaves
// identically on big- and little-endian hosts. VarInt / ZigZag helpers live in
// varint.h; this file provides the raw cursor machinery.
// =============================================================================
#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <stdexcept>

namespace obsidian::encoding {

class ByteReader;
class ByteWriter;

// Forward declarations (implemented in varint.h, included after this file).
uint32_t read_varuint32(ByteReader& r);
void write_varuint32(ByteWriter& w, uint32_t value);

// Read cursor over a borrowed, non-owning byte span.
class ByteReader {
public:
    ByteReader(const uint8_t* data, size_t size) : data_(data), size_(size), pos_(0) {}

    size_t pos() const { return pos_; }
    size_t remaining() const { return size_ - pos_; }
    bool has(size_t n) const { return remaining() >= n; }
    void seek(size_t p) { pos_ = p; }
    const uint8_t* ptr_at(size_t off) const { return data_ + off; }

    void skip(size_t n) { pos_ += n; }

    uint8_t u8() {
        require(1);
        return data_[pos_++];
    }
    int8_t i8() { return (int8_t)u8(); }

    uint16_t u16() {
        require(2);
        uint16_t v = (uint16_t)data_[pos_] | ((uint16_t)data_[pos_+1] << 8);
        pos_ += 2; return v;
    }
    int16_t i16() { return (int16_t)u16(); }

    uint32_t u32() {
        require(4);
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) v |= ((uint32_t)data_[pos_ + i]) << (8 * i);
        pos_ += 4; return v;
    }
    int32_t i32() { return (int32_t)u32(); }

    uint64_t u64() {
        require(8);
        uint64_t v = 0;
        for (int i = 0; i < 8; ++i) v |= ((uint64_t)data_[pos_ + i]) << (8 * i);
        pos_ += 8; return v;
    }
    int64_t i64() { return (int64_t)u64(); }

    float f32() {
        uint32_t bits = u32();
        float f; std::memcpy(&f, &bits, 4); return f;
    }
    double f64() {
        uint64_t bits = u64();
        double d; std::memcpy(&d, &bits, 8); return d;
    }

    // Read `n` bytes into dst.
    void read(void* dst, size_t n) {
        require(n);
        std::memcpy(dst, data_ + pos_, n);
        pos_ += n;
    }

    // Read a length-prefixed (VarInt length) UTF-8 string.
    std::string string() {
        uint32_t len = obsidian::encoding::read_varuint32(*this);
        std::string s;
        s.resize(len);
        read(&s[0], len);
        return s;
    }

private:
    void require(size_t n) const {
        if (!has(n)) throw std::runtime_error("ByteReader: read past end of buffer");
    }
    const uint8_t* data_;
    size_t size_;
    size_t pos_;
};

// Growable write buffer with little-endian helpers.
class ByteWriter {
public:
    const std::vector<uint8_t>& data() const { return buf_; }
    size_t size() const { return buf_.size(); }
    void reserve(size_t n) { buf_.reserve(n); }

    void u8(uint8_t v) { buf_.push_back(v); }
    void i8(int8_t v) { buf_.push_back((uint8_t)v); }

    void u16(uint16_t v) { buf_.push_back((uint8_t)(v & 0xFF)); buf_.push_back((uint8_t)((v >> 8) & 0xFF)); }
    void i16(int16_t v) { u16((uint16_t)v); }

    void u32(uint32_t v) { for (int i = 0; i < 4; ++i) buf_.push_back((uint8_t)((v >> (8*i)) & 0xFF)); }
    void i32(int32_t v) { u32((uint32_t)v); }

    void u64(uint64_t v) { for (int i = 0; i < 8; ++i) buf_.push_back((uint8_t)((v >> (8*i)) & 0xFF)); }
    void i64(int64_t v) { u64((uint64_t)v); }

    void f32(float v) { uint32_t bits; std::memcpy(&bits, &v, 4); u32(bits); }
    void f64(double v) { uint64_t bits; std::memcpy(&bits, &v, 8); u64(bits); }

    void bytes(const void* src, size_t n) {
        const uint8_t* p = (const uint8_t*)src;
        buf_.insert(buf_.end(), p, p + n);
    }
    void raw(const std::vector<uint8_t>& v) { buf_.insert(buf_.end(), v.begin(), v.end()); }
    // Patch a little-endian u16 previously written at absolute offset `pos`.
    void patch_u16(size_t pos, uint16_t v) {
        buf_[pos] = (uint8_t)(v & 0xFF);
        buf_[pos + 1] = (uint8_t)(v >> 8);
    }

    void string(const std::string& s) {
        write_varuint32(*this, (uint32_t)s.size());
        bytes(s.data(), s.size());
    }

private:
    std::vector<uint8_t> buf_;
};

} // namespace obsidian::encoding
