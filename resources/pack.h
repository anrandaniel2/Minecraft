#pragma once

#include "resources/json.h"

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace obsidian::resources {

struct PackManifest {
    std::string name;
    std::string description;
    std::string type;
    std::vector<int> version{0, 0, 0};
};

struct ResourcePack {
    std::filesystem::path path;
    PackManifest manifest;
    std::map<std::string, std::vector<std::uint8_t>> files;

    const std::vector<std::uint8_t>* read(const std::string& path) const;
    std::string text(const std::string& path) const;
};

class PackManager {
public:
    bool load(const std::filesystem::path& path, std::string* error = nullptr);
    bool load_directory(const std::filesystem::path& path, ResourcePack& pack, std::string* error);
    bool load_zip(const std::filesystem::path& path, ResourcePack& pack, std::string* error);
    void clear() { packs_.clear(); }
    const std::vector<ResourcePack>& packs() const { return packs_; }
    ResourcePack* active();
    const ResourcePack* active() const;
    void set_active(std::size_t index);

private:
    std::vector<ResourcePack> packs_;
    std::size_t active_index_ = 0;
    bool has_active_ = false;
};

bool validate_manifest(const std::vector<std::uint8_t>& bytes, PackManifest& manifest,
                       std::string* error = nullptr);

} // namespace obsidian::resources
