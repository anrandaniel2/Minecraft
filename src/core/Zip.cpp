#include "core/Zip.h"
#include "miniz.h"

#include <algorithm>
#include <cstring>

namespace obsidian::zip {

bool rawInflate(std::span<const uint8_t> src, std::vector<uint8_t>& out, size_t maxOut) {
    if (src.empty()) return false;
    mz_stream s{};
    if (mz_inflateInit2(&s, -MZ_DEFAULT_WINDOW_BITS) != MZ_OK) return false;
    s.next_in = const_cast<unsigned char*>(src.data());
    s.avail_in = static_cast<unsigned>(src.size());
    out.resize(maxOut);
    s.next_out = out.data();
    s.avail_out = static_cast<unsigned>(out.size());
    int rc = mz_inflate(&s, MZ_FINISH);
    size_t produced = s.total_out;
    mz_inflateEnd(&s);
    if (rc != MZ_STREAM_END) {
        if (rc != MZ_BUF_ERROR || produced == 0) return false;
    }
    out.resize(produced);
    return true;
}

bool rawDeflate(std::span<const uint8_t> src, std::vector<uint8_t>& out, int level) {
    mz_stream s{};
    if (mz_deflateInit2(&s, level, MZ_DEFLATED, -MZ_DEFAULT_WINDOW_BITS, 8, MZ_DEFAULT_STRATEGY) != MZ_OK)
        return false;
    s.next_in = const_cast<unsigned char*>(src.data());
    s.avail_in = static_cast<unsigned>(src.size());
    mz_ulong bound = mz_deflateBound(&s, static_cast<mz_ulong>(src.size()));
    out.resize(bound);
    s.next_out = out.data();
    s.avail_out = static_cast<unsigned>(out.size());
    int rc = mz_deflate(&s, MZ_FINISH);
    size_t produced = s.total_out;
    mz_deflateEnd(&s);
    if (rc != MZ_STREAM_END) return false;
    out.resize(produced);
    return true;
}

bool inflate(std::span<const uint8_t> src, std::vector<uint8_t>& out, size_t maxOut) {
    if (src.empty()) return false;
    out.resize(maxOut);
    size_t outLen = out.size();
    int rc = mz_uncompress(out.data(), &outLen, src.data(), src.size());
    if (rc != MZ_OK) {
        unsigned long destLen = 0;
        rc = mz_uncompress(nullptr, &destLen, src.data(), src.size());
        if (rc != MZ_OK || destLen > maxOut) return false;
        out.resize(destLen);
        outLen = destLen;
        rc = mz_uncompress(out.data(), &outLen, src.data(), src.size());
        if (rc != MZ_OK) return false;
    }
    out.resize(outLen);
    return true;
}

bool deflate(std::span<const uint8_t> src, std::vector<uint8_t>& out, int level) {
    unsigned long destLen = mz_compressBound(static_cast<unsigned long>(src.size()));
    out.resize(destLen);
    int rc = mz_compress2(out.data(), &destLen, src.data(), static_cast<unsigned long>(src.size()), level);
    if (rc != MZ_OK) return false;
    out.resize(destLen);
    return true;
}

bool snappyInflate(std::span<const uint8_t> src, std::vector<uint8_t>& out, size_t maxOut) {
    size_t pos = 0;
    // S2 stream identifier chunk: 0xff, length varint (0), 0x00 padding
    if (pos < src.size() && src[pos] == 0xff) {
        ++pos;
        uint32_t chunkLen = 0, shift = 0;
        while (pos < src.size() && shift < 35) {
            uint8_t b = src[pos++];
            chunkLen |= uint32_t(b & 0x7f) << shift;
            if (!(b & 0x80)) break;
            shift += 7;
        }
        if (chunkLen > 0) pos += chunkLen;
    }
    uint32_t uncompressed = 0;
    {
        uint32_t shift = 0;
        while (pos < src.size() && shift < 35) {
            uint8_t b = src[pos++];
            uncompressed |= uint32_t(b & 0x7f) << shift;
            if (!(b & 0x80)) break;
            shift += 7;
        }
    }
    if (uncompressed > maxOut) return false;
    out.clear();
    out.reserve(uncompressed);
    while (pos < src.size()) {
        uint8_t tag = src[pos++];
        uint32_t kind = tag & 3;
        if (kind == 0) {
            uint32_t len = tag >> 2;
            if (len < 60) ++len;
            else {
                uint32_t extra = len - 59;
                if (pos + extra > src.size()) return false;
                len = 0;
                for (uint32_t i = 0; i < extra; ++i) len |= uint32_t(src[pos++]) << (8 * i);
                ++len;
            }
            if (pos + len > src.size() || out.size() + len > maxOut) return false;
            out.insert(out.end(), src.begin() + pos, src.begin() + pos + len);
            pos += len;
        } else {
            uint32_t len = 0, offset = 0;
            if (kind == 1) {
                if (pos >= src.size()) return false;
                len = 4 + ((tag >> 2) & 7);
                offset = (uint32_t(tag & 0xe0) << 3) | src[pos++];
            } else if (kind == 2) {
                if (pos + 2 > src.size()) return false;
                len = (tag >> 2) + 1;
                offset = uint16_t(src[pos]) | (uint16_t(src[pos + 1]) << 8);
                pos += 2;
            } else {
                if (pos + 4 > src.size()) return false;
                len = (tag >> 2) + 1;
                offset = uint32_t(src[pos]) | (uint32_t(src[pos + 1]) << 8) |
                         (uint32_t(src[pos + 2]) << 16) | (uint32_t(src[pos + 3]) << 24);
                pos += 4;
            }
            if (offset == 0 || offset > out.size()) return false;
            if (out.size() + len > maxOut) return false;
            for (uint32_t i = 0; i < len; ++i) out.push_back(out[out.size() - offset]);
        }
    }
    return out.size() == uncompressed || uncompressed == 0;
}

} // namespace obsidian::zip
