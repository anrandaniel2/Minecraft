#pragma once
// Minimal ZIP reader for .zip/.mcpack resource packs. Supports stored
// and deflated entries (deflate via zlib when the build links it;
// otherwise deflated entries report unsupported). Reading is bounded:
// entry count and uncompressed sizes are capped to keep hostile packs
// from exhausting memory.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace obsidian {

struct ZipEntryInfo {
    std::string name;
    uint64_t compressed_size = 0;
    uint64_t uncompressed_size = 0;
    uint32_t method = 0; // 0 stored, 8 deflate
};

class ZipReader {
public:
    // Parses the central directory. Returns false on malformed input.
    bool open(const uint8_t* data, size_t size);
    bool open(const std::vector<uint8_t>& bytes) { return open(bytes.data(), bytes.size()); }
    const std::vector<ZipEntryInfo>& entries() const { return infos_; }
    bool has_entry(const std::string& name) const;
    // Extracts and (when supported) inflates one entry.
    std::optional<std::vector<uint8_t>> read_entry(const std::string& name) const;
    std::optional<std::string> read_text(const std::string& name) const {
        auto bytes = read_entry(name);
        if (!bytes) return std::nullopt;
        return std::string(bytes->begin(), bytes->end());
    }

private:
    struct Located {
        ZipEntryInfo info;
        size_t local_header_offset = 0;
    };
    const uint8_t* data_ = nullptr;
    size_t size_ = 0;
    std::vector<Located> entries_;
    std::vector<ZipEntryInfo> infos_;
};

} // namespace obsidian
