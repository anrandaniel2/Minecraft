#include "zip_reader.hpp"

#if defined(OBSIDIAN_HAS_ZLIB)
#include <zlib.h>
#endif

#include <algorithm>
#include <cstring>

namespace obsidian {
namespace {

uint16_t u16le(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
}
uint32_t u32le(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
constexpr uint64_t kMaxEntryBytes = 64ull << 20;
constexpr size_t kMaxEntries = 100000;

} // namespace

bool ZipReader::open(const uint8_t* data, size_t size) {
    entries_.clear();
    infos_.clear();
    data_ = data;
    size_ = size;
    if (!data || size < 22) return false;
    // Find End Of Central Directory (scan last 64 KiB + comment slack).
    size_t eocd = SIZE_MAX;
    size_t scan_start = size > (65536 + 22) ? size - (65536 + 22) : 0;
    for (size_t i = size - 22 + 1; i-- > scan_start;) {
        if (u32le(data + i) == 0x06054b50u) { eocd = i; break; }
        if (i == 0) break;
    }
    if (eocd == SIZE_MAX) return false;
    uint16_t entries_total = u16le(data + eocd + 10);
    uint32_t cd_offset = u32le(data + eocd + 16);
    if (entries_total > kMaxEntries) return false;
    size_t pos = cd_offset;
    for (uint16_t i = 0; i < entries_total; ++i) {
        if (pos + 46 > size) return false;
        if (u32le(data + pos) != 0x02014b50u) return false;
        ZipEntryInfo info;
        info.method = u16le(data + pos + 10);
        info.compressed_size = u32le(data + pos + 20);
        info.uncompressed_size = u32le(data + pos + 24);
        uint16_t name_len = u16le(data + pos + 28);
        uint16_t extra_len = u16le(data + pos + 30);
        uint16_t comment_len = u16le(data + pos + 32);
        uint32_t local_offset = u32le(data + pos + 42);
        if (info.uncompressed_size > kMaxEntryBytes) return false;
        if (pos + 46 + name_len > size) return false;
        info.name.assign(reinterpret_cast<const char*>(data + pos + 46), name_len);
        entries_.push_back({info, local_offset});
        infos_.push_back(info);
        pos += 46 + name_len + extra_len + comment_len;
    }
    return true;
}

bool ZipReader::has_entry(const std::string& name) const {
    for (const auto& e : entries_)
        if (e.info.name == name) return true;
    return false;
}

std::optional<std::vector<uint8_t>> ZipReader::read_entry(const std::string& name) const {
    for (const auto& entry : entries_) {
        if (entry.info.name != name) continue;
        size_t pos = entry.local_header_offset;
        if (pos + 30 > size_ || u32le(data_ + pos) != 0x04034b50u) return std::nullopt;
        uint16_t name_len = u16le(data_ + pos + 26);
        uint16_t extra_len = u16le(data_ + pos + 28);
        size_t data_offset = pos + 30 + name_len + extra_len;
        if (data_offset + entry.info.compressed_size > size_) return std::nullopt;
        const uint8_t* raw = data_ + data_offset;
        if (entry.info.method == 0) {
            return std::vector<uint8_t>(raw, raw + entry.info.compressed_size);
        }
#if defined(OBSIDIAN_HAS_ZLIB)
        if (entry.info.method == 8) {
            std::vector<uint8_t> out(static_cast<size_t>(entry.info.uncompressed_size));
            uLongf out_len = static_cast<uLongf>(out.size());
            int rc = uncompress(out.data(), &out_len, raw,
                                static_cast<uLong>(entry.info.compressed_size));
            if (rc != Z_OK) return std::nullopt;
            out.resize(static_cast<size_t>(out_len));
            return out;
        }
#else
        (void)raw;
#endif
        return std::nullopt; // unsupported compression method
    }
    return std::nullopt;
}

} // namespace obsidian
