// OBSIDIAN - Native DEFLATE / zlib decompression implementation.
#include "engine/core/encoding/inflate.h"
#include <algorithm>
#include <array>

namespace obsidian::encoding {
namespace {

constexpr size_t kMaxOutput = 256u * 1024u * 1024u;

class BitReader {
public:
    BitReader(const uint8_t* d, size_t n) : d_(d), n_(n) {}

    uint32_t bits(int count) {
        uint32_t v = 0;
        for (int i = 0; i < count; ++i) {
            uint32_t b = bit();
            v |= (b << i);
        }
        return v;
    }
    uint32_t bit() {
        if (bitPos_ >= n_ * 8) { failed_ = true; return 0; }
        uint32_t b = (d_[bitPos_ >> 3] >> (bitPos_ & 7)) & 1u;
        ++bitPos_;
        return b;
    }
    void align_byte() { bitPos_ = (bitPos_ + 7) & ~(size_t)7; }
    bool failed() const { return failed_; }
    size_t byte_pos() const { return bitPos_ >> 3; }
    size_t remaining_bytes() const { return (bitPos_ + 7) / 8 < n_ ? n_ - (bitPos_ + 7) / 8 : 0; }
    const uint8_t* data() const { return d_; }

private:
    const uint8_t* d_;
    size_t n_;
    size_t bitPos_ = 0;
    bool failed_ = false;
};

struct Huffman {
    std::array<uint16_t, 16> count{};
    std::array<uint16_t, 16> firstCode{};
    std::array<uint16_t, 16> firstSymbol{};
    std::array<uint16_t, 288> symbol{};
    int maxBits = 0;

    bool build(const uint8_t* lengths, int n) {
        count.fill(0);
        maxBits = 0;
        for (int i = 0; i < n; ++i) {
            if (lengths[i] > 15) return false;
            ++count[lengths[i]];
            if (lengths[i] > maxBits) maxBits = lengths[i];
        }
        if (count[0] == n) { maxBits = 0; return true; } // empty tree
        // Check for oversubscribed codes.
        int left = 1;
        for (int len = 1; len <= 15; ++len) {
            left = (left << 1) - count[len];
            if (left < 0) return false;
        }
        // Incomplete trees are invalid except for the single-symbol case.
        if (left > 0 && !((maxBits == 1 && count[1] == 1))) {
            // DEFLATE allows incomplete distance trees with one code (RFC1951
            // §3.2.2) and fixed distance tree has 32 codes of length 5 (full).
        }
        std::array<uint16_t, 16> offs{};
        uint16_t sum = 0;
        for (int len = 1; len <= 15; ++len) {
            firstCode[len] = (uint16_t)(sum << 1); // placeholder; fixed below
            offs[len] = sum;
            sum = (uint16_t)(sum + count[len]);
        }
        uint32_t code = 0;
        for (int len = 1; len <= 15; ++len) {
            code = (code + (len == 1 ? 0 : count[len - 1])) << (len == 1 ? 0 : 1);
            firstCode[len] = (uint16_t)code;
            firstSymbol[len] = offs[len];
        }
        std::array<uint16_t, 16> next{};
        for (int i = 0; i < n; ++i) {
            int l = lengths[i];
            if (l) symbol[offs[l] + next[l]++] = (uint16_t)i;
        }
        return true;
    }

    int decode(BitReader& br) const {
        if (maxBits == 0) return -1;
        int code = 0;
        for (int len = 1; len <= maxBits; ++len) {
            code = (code << 1) | (int)br.bit();
            if (br.failed()) return -1;
            int idx = code - firstCode[len];
            if (idx >= 0 && idx < count[len])
                return symbol[firstSymbol[len] + idx];
        }
        return -1;
    }
};

// Length base & extra bit counts (RFC1951 §3.2.5)
constexpr std::array<uint16_t, 29> kLenBase = {
    3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,
    35,43,51,59,67,83,99,115,131,163,195,227,258
};
constexpr std::array<uint8_t, 29> kLenExtra = {
    0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,
    3,3,3,3,4,4,4,4,5,5,5,5,0
};
// Distance base & extra bit counts
constexpr std::array<uint16_t, 30> kDistBase = {
    1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,
    257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
};
constexpr std::array<uint8_t, 30> kDistExtra = {
    0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,
    7,7,8,8,9,9,10,10,11,11,12,12,13,13
};
constexpr std::array<uint8_t, 19> kCodeLenOrder = {
    16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15
};

void build_fixed(Huffman& lit, Huffman& dist) {
    std::array<uint8_t, 288> ll{};
    for (int i = 0; i <= 143; ++i) ll[i] = 8;
    for (int i = 144; i <= 255; ++i) ll[i] = 9;
    for (int i = 256; i <= 279; ++i) ll[i] = 7;
    for (int i = 280; i <= 287; ++i) ll[i] = 8;
    lit.build(ll.data(), 288);
    std::array<uint8_t, 32> dl{};
    dl.fill(5);
    dist.build(dl.data(), 32);
}

bool build_dynamic(BitReader& br, Huffman& lit, Huffman& dist) {
    int hlit = (int)br.bits(5) + 257;
    int hdist = (int)br.bits(5) + 1;
    int hclen = (int)br.bits(4) + 4;
    if (hlit > 286 || hdist > 30) return false; // 286/287 & 30/31 reserved
    std::array<uint8_t, 19> cl{};
    for (int i = 0; i < hclen; ++i) cl[kCodeLenOrder[i]] = (uint8_t)br.bits(3);
    Huffman clTree;
    if (!clTree.build(cl.data(), 19)) return false;
    std::array<uint8_t, 288 + 32> lengths{};
    int total = hlit + hdist;
    int i = 0;
    while (i < total) {
        int sym = clTree.decode(br);
        if (sym < 0) return false;
        if (sym < 16) { lengths[i++] = (uint8_t)sym; }
        else if (sym == 16) {
            if (i == 0) return false;
            uint8_t prev = lengths[i - 1];
            int rep = 3 + (int)br.bits(2);
            if (i + rep > total) return false;
            for (int k = 0; k < rep; ++k) lengths[i++] = prev;
        } else if (sym == 17) {
            int rep = 3 + (int)br.bits(3);
            if (i + rep > total) return false;
            for (int k = 0; k < rep; ++k) lengths[i++] = 0;
        } else if (sym == 18) {
            int rep = 11 + (int)br.bits(7);
            if (i + rep > total) return false;
            for (int k = 0; k < rep; ++k) lengths[i++] = 0;
        } else return false;
    }
    if (!lit.build(lengths.data(), hlit)) return false;
    if (!dist.build(lengths.data() + hlit, hdist)) return false;
    return true;
}

} // namespace

bool inflate_raw(const uint8_t* data, size_t size, std::vector<uint8_t>& out, size_t maxOutput) {
    if (!data && size) return false;
    size_t limit = maxOutput ? std::min(maxOutput, kMaxOutput) : kMaxOutput;
    out.clear();
    BitReader br(data, size);
    Huffman lit, dist;
    bool final = false;
    while (!final) {
        if (br.failed()) return false;
        final = br.bit() != 0;
        uint32_t type = br.bits(2);
        if (type == 0) { // stored (uncompressed)
            br.align_byte();
            if (br.remaining_bytes() < 4) return false;
            const uint8_t* p = br.data() + br.byte_pos();
            uint16_t len = (uint16_t)(p[0] | (p[1] << 8));
            uint16_t nlen = (uint16_t)(p[2] | (p[3] << 8));
            if ((uint16_t)~len != nlen) return false;
            // Advance bitreader by 4 bytes + len.
            br.bits(32);
            if (br.remaining_bytes() < len) return false;
            if (out.size() + len > limit) return false;
            for (uint16_t i = 0; i < len; ++i) out.push_back((uint8_t)br.bits(8));
        } else if (type == 1 || type == 2) {
            if (type == 1) build_fixed(lit, dist);
            else if (!build_dynamic(br, lit, dist)) return false;
            for (;;) {
                int sym = lit.decode(br);
                if (sym < 0) return false;
                if (sym < 256) {
                    if (out.size() + 1 > limit) return false;
                    out.push_back((uint8_t)sym);
                } else if (sym == 256) {
                    break;
                } else if (sym <= 285) {
                    int li = sym - 257;
                    uint32_t length = kLenBase[li] + br.bits(kLenExtra[li]);
                    int dsym = dist.decode(br);
                    if (dsym < 0 || dsym >= 30) return false;
                    uint32_t distance = kDistBase[dsym] + br.bits(kDistExtra[dsym]);
                    if (distance == 0 || distance > out.size() || distance > 32768) return false;
                    if (out.size() + length > limit) return false;
                    size_t start = out.size() - distance;
                    for (uint32_t k = 0; k < length; ++k)
                        out.push_back(out[start + k]); // overlap-safe
                } else return false; // 286/287 invalid
                if (br.failed()) return false;
            }
        } else return false; // reserved block type 3
    }
    return !br.failed();
}

uint32_t adler32(const uint8_t* data, size_t size) {
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < size; ++i) {
        a = (a + data[i]) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}

bool zlib_decompress(const uint8_t* data, size_t size, std::vector<uint8_t>& out, size_t maxOutput) {
    if (size < 6 || !data) return false;
    uint8_t cmf = data[0], flg = data[1];
    if ((cmf & 0x0F) != 8) return false;            // DEFLATE method
    if (((cmf << 8) | flg) % 31 != 0) return false; // header checksum
    if (flg & 0x20) return false;                   // preset dictionary unsupported
    if (!inflate_raw(data + 2, size - 6, out, maxOutput)) return false;
    // Adler-32 is big-endian in the last 4 bytes.
    uint32_t expected = ((uint32_t)data[size - 4] << 24) |
                        ((uint32_t)data[size - 3] << 16) |
                        ((uint32_t)data[size - 2] << 8) |
                         (uint32_t)data[size - 1];
    return adler32(out.data(), out.size()) == expected;
}

namespace {

// Write one stored DEFLATE block into `out`.
void write_stored_block(std::vector<uint8_t>& out, const uint8_t* data, size_t size,
                        bool finalBlock) {
    out.push_back((uint8_t)(finalBlock ? 0x01 : 0x00));
    uint16_t len = (uint16_t)size;
    out.push_back((uint8_t)(len & 0xFF));
    out.push_back((uint8_t)(len >> 8));
    out.push_back((uint8_t)(~len & 0xFF));
    out.push_back((uint8_t)((~len >> 8) & 0xFF));
    out.insert(out.end(), data, data + size);
}

} // namespace

bool zlib_compress(const uint8_t* data, size_t size, std::vector<uint8_t>& out) {
    // zlib header: CM=8 (deflate), CINFO=7 (32K window), FCHECK so that
    // (CMF*256 + FLG) % 31 == 0 -> 0x78 0x01.
    out.push_back(0x78);
    out.push_back(0x01);
    if (size == 0) {
        write_stored_block(out, nullptr, 0, true);
    } else {
        size_t off = 0;
        while (off < size) {
            size_t chunk = size - off > 65535 ? 65535 : size - off;
            write_stored_block(out, data + off, chunk, off + chunk >= size);
            off += chunk;
        }
    }
    // Adler-32 over the uncompressed data, big-endian.
    uint32_t a = adler32(data, size);
    out.push_back((uint8_t)((a >> 24) & 0xFF));
    out.push_back((uint8_t)((a >> 16) & 0xFF));
    out.push_back((uint8_t)((a >> 8) & 0xFF));
    out.push_back((uint8_t)(a & 0xFF));
    return true;
}

} // namespace obsidian::encoding
