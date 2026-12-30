// OBSIDIAN - Resource pack management implementation.
#include "resources/resource_pack.h"

#include <cstring>
#include <string>

#include "engine/core/encoding/inflate.h"

namespace obsidian::resources {

using obsidian::encoding::zlib_decompress;
using obsidian::ui::json::Value;

// ---------------------------------------------------------------------------
// Minimal tar reader (ustar, 512-byte blocks)
// ---------------------------------------------------------------------------
namespace {

struct TarEntry {
    std::string name;
    std::vector<uint8_t> data;
};

// Read one octal number from tar header at `offset` (variable length).
size_t tar_octal(const uint8_t* hdr, size_t offset, size_t maxLen) {
    size_t val = 0;
    for (size_t i = 0; i < maxLen; ++i) {
        char c = (char)hdr[offset + i];
        if (c < '0' || c > '7') break;
        val = val * 8 + (size_t)(c - '0');
    }
    return val;
}

bool read_tar(const uint8_t* data, size_t size, std::vector<TarEntry>& out) {
    size_t pos = 0;
    while (pos + 512 <= size) {
        const uint8_t* hdr = data + pos;
        // Empty block (all zeros) = end of archive.
        bool allZero = true;
        for (size_t i = 0; i < 512; ++i) {
            if (hdr[i] != 0) { allZero = false; break; }
        }
        if (allZero) break;
        // Name: NUL-terminated string at offset 0 (up to 100 bytes).
        size_t nameLen = 0;
        while (nameLen < 100 && hdr[nameLen] != 0) ++nameLen;
        std::string name(reinterpret_cast<const char*>(hdr), nameLen);
        size_t fileSize = tar_octal(hdr, 124, 12);
        char typeflag = (char)hdr[156];
        size_t headerEnd = pos + 512;
        if (headerEnd + fileSize > size) return false; // truncated
        if (typeflag == '0' || typeflag == '\0') {
            TarEntry e;
            e.name = name;
            e.data.assign(data + headerEnd, data + headerEnd + fileSize);
            out.push_back(std::move(e));
        }
        // Next file starts at the next 512 boundary.
        size_t advance = (fileSize + 511) / 512 * 512;
        pos = headerEnd + advance;
    }
    return true;
}

} // namespace

bool ResourcePack::load_manifest(const std::string& jsonText) {
    Value v;
    if (!Value::parse(jsonText, v) || !v.is_object()) return false;
    manifest_.name = v.get_string("pack_name", v.get_string("name", ""));
    manifest_.description = v.get_string("description", "");
    if (v.has("pack_version")) {
        const Value& ver = v.at("pack_version");
        if (ver.is_array() && ver.as_array().size() >= 2) {
            manifest_.version[0] = (int)ver.as_array()[0].as_number();
            manifest_.version[1] = (int)ver.as_array()[1].as_number();
        }
    }
    if (v.has("pack_type")) manifest_.packType = v.get_string("pack_type", "client");
    valid_ = !manifest_.name.empty();
    return valid_;
}

bool ResourcePack::load_directory(const std::string& root) {
    // Loose pack layout: root/pack.mcmeta (+ textures/...). Directory
    // walking is not possible portably in the sandbox, so directory packs
    // are indexed by explicitly registering textures; the manifest is read
    // from the provided JSON text by load_manifest. The directory form is
    // kept for API completeness (the mcpack archive form is the primary).
    (void)root;
    valid_ = false;
    return false;
}

bool ResourcePack::load_mcpack(const uint8_t* data, size_t size) {
    textures_.clear();
    valid_ = false;

    std::vector<uint8_t> inflated;
    if (!zlib_decompress(data, size, inflated)) return false;

    std::vector<TarEntry> entries;
    if (!read_tar(inflated.data(), inflated.size(), entries)) return false;

    std::string manifestJson;
    for (const auto& e : entries) {
        if (e.name == "pack.mcmeta") {
            manifestJson.assign(e.data.begin(), e.data.end());
        } else if (e.name.size() >= 4 && e.name.compare(e.name.size() - 4, 4, ".png") == 0) {
            // Strip the .png suffix for the logical texture path.
            std::string path = e.name.substr(0, e.name.size() - 4);
            index_texture(path, e.data.data(), e.data.size());
        }
    }
    if (manifestJson.empty()) return false;
    if (!load_manifest(manifestJson)) return false;
    return valid_;
}

bool ResourcePack::index_texture(const std::string& path, const uint8_t* png, size_t size) {
    PackTexture t;
    t.path = path;
    if (!png_decode(png, size, t.image)) return false;
    if (!t.image.valid()) return false;
    textures_[path] = std::move(t);
    return true;
}

const PackTexture* ResourcePack::find_texture(const std::string& path) const {
    auto it = textures_.find(path);
    return it == textures_.end() ? nullptr : &it->second;
}

} // namespace obsidian::resources
