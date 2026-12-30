#pragma once
// Resource-pack discovery, manifest parsing, pack-stack ordering, and
// compiled asset registries (block definitions from blocks.json,
// terrain texture tiles from terrain_texture.json, geometry/sound
// identifier inventories). Packs are read from a directory of folders
// and/or .zip/.mcpack files. No Minecraft assets are shipped; everything
// here operates on user-provided packs at runtime.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "../engine/core/json.hpp"
#include "../world/block_def.hpp"
#include "zip_reader.hpp"

namespace obsidian {

struct PackDependency {
    std::string uuid;
    std::array<int, 3> version{0, 0, 0};
};

struct PackManifest {
    std::string uuid;
    std::array<int, 3> version{0, 0, 0};
    std::optional<std::array<int, 3>> min_engine_version;
    std::string name;
    std::string description;
    std::vector<PackDependency> dependencies;
};

std::optional<PackManifest> parse_pack_manifest(const JsonValue& manifest_json,
                                                std::string* error = nullptr);

// One discovered pack: either a directory or an archive file.
struct DiscoveredPack {
    std::filesystem::path location;
    bool is_archive = false;
    std::vector<uint8_t> archive_bytes; // for archives (bounded read)
    PackManifest manifest;
    bool manifest_ok = false;
    std::string error;
};

// Scans `directory` (non-recursive) for pack folders and .zip/.mcpack
// files, reading each manifest. Invalid packs are reported in-place
// (manifest_ok=false) instead of aborting discovery.
std::vector<DiscoveredPack> discover_packs(const std::filesystem::path& directory);

// Orders packs so dependencies come before dependents (stable for packs
// without edges). Packs whose dependencies are missing are kept but
// reported via `missing` (uuid, dependent name) pairs.
std::vector<const DiscoveredPack*> order_pack_stack(
    const std::vector<DiscoveredPack>& packs,
    std::vector<std::pair<std::string, std::string>>& missing);

// ---- compiled asset side ------------------------------------------------

struct TextureTile {
    std::string name;
    std::string path; // pack-relative texture path
    uint32_t width = 16, height = 16; // filled when the PNG is readable
};

struct TileRect {
    float u0 = 0.0f, v0 = 0.0f, u1 = 0.0f, v1 = 0.0f;
    uint32_t x = 0, y = 0, w = 0, h = 0;
};

// Shelf packer for the terrain atlas. Tiles are placed left-to-right on
// shelves; the result reports the atlas size and per-tile UVs. Padding
// separates tiles so distant mip levels do not bleed.
struct AtlasPacker {
    explicit AtlasPacker(uint32_t max_width = 4096, uint32_t padding = 0)
        : max_width_(max_width), padding_(padding) {}
    void add_tile(const TextureTile& tile) { tiles_.push_back(tile); }
    // Runs packing; returns false if a tile exceeds the atlas width.
    bool pack();
    uint32_t width() const { return width_; }
    uint32_t height() const { return height_; }
    const TileRect* rect_for(const std::string& name) const;
    size_t tile_count() const { return rects_.size(); }

private:
    uint32_t max_width_;
    uint32_t padding_;
    std::vector<TextureTile> tiles_;
    std::unordered_map<std::string, TileRect> rects_;
    uint32_t width_ = 0, height_ = 0;
};

// Applies one pack to the registries: parses blocks/blocks.json into
// BlockDef tile/sound overrides, terrain_texture.json into atlas tiles,
// and inventories geometry/animation/sound identifiers.
struct PackLoadReport {
    size_t block_defs_parsed = 0;
    size_t tiles_registered = 0;
    size_t geometries_seen = 0;
    std::vector<std::string> warnings;
};

class PackAssets {
public:
    // Loads a directory pack.
    PackLoadReport load_directory(const std::filesystem::path& root, BlockRegistry& blocks,
                                  AtlasPacker& atlas);
    // Loads an archive pack from memory.

    PackLoadReport load_archive(const std::vector<uint8_t>& bytes, BlockRegistry& blocks,
                                AtlasPacker& atlas);

    const std::vector<std::string>& geometry_identifiers() const { return geometries_; }
    const std::vector<std::string>& animation_identifiers() const { return animations_; }
    const std::vector<std::string>& sound_identifiers() const { return sounds_; }
    const std::vector<TextureTile>& tiles() const { return tiles_; }

private:
    PackLoadReport load_from_reader(const std::function<std::optional<std::string>(const std::string&)>& read_text_file,
                                    const std::function<std::optional<std::vector<uint8_t>>(const std::string&)>& read_binary_file,
                                    BlockRegistry& blocks, AtlasPacker& atlas);
    std::vector<std::string> geometries_, animations_, sounds_;
    std::vector<TextureTile> tiles_;
};

} // namespace obsidian
