#include "resource_pack.hpp"

#include "../engine/core/log.hpp"
#include "png_info.hpp"
#include "../graphics/vertex.hpp"

#include <algorithm>
#include <fstream>
#include <queue>
#include <set>
#include <sstream>

namespace obsidian {
namespace fs = std::filesystem;
namespace {

std::array<int, 3> parse_version_array(const JsonValue& v) {
    std::array<int, 3> out{0, 0, 0};
    if (!v.is_array()) return out;
    const auto& arr = v.as_array();
    for (size_t i = 0; i < arr.size() && i < 3; ++i) out[i] = static_cast<int>(arr[i].as_int(0));
    return out;
}

std::optional<std::string> read_file_text(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream ss;
    ss << in.rdbuf();
    if (in.bad()) return std::nullopt;
    return ss.str();
}

std::optional<std::vector<uint8_t>> read_file_bytes(const fs::path& path, uint64_t max_bytes) {
    std::error_code ec;
    uint64_t size = fs::file_size(path, ec);
    if (ec || size > max_bytes) return std::nullopt;
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    std::vector<uint8_t> data(static_cast<size_t>(size));
    in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
    if (!in && !in.eof()) return std::nullopt;
    return data;
}

bool is_archive_name(const fs::path& p) {
    std::string ext = p.extension().string();
    return ext == ".zip" || ext == ".mcpack";
}

PackManifest manifest_from_archive(const std::vector<uint8_t>& bytes, bool& ok, std::string& error) {
    PackManifest manifest;
    ZipReader zip;
    ok = false;
    if (!zip.open(bytes)) { error = "unreadable archive"; return manifest; }
    auto text = zip.read_text("manifest.json");
    if (!text) {
        // tolerate a single top-level folder wrapping the pack
        for (const auto& entry : zip.entries()) {
            const std::string& n = entry.name;
            size_t slash = n.find('/');
            if (slash != std::string::npos && n.substr(slash + 1) == "manifest.json") {
                text = zip.read_text(n);
                break;
            }
        }
    }
    if (!text) { error = "missing manifest.json"; return manifest; }
    std::string parse_error;
    auto json = parse_json(*text, &parse_error);
    if (!json) { error = "manifest parse: " + parse_error; return manifest; }
    auto parsed = parse_pack_manifest(*json, &error);
    if (!parsed) return manifest;
    ok = true;
    return *parsed;
}

// Parses Bedrock blocks.json texture field variants into per-face tile names.
void blocks_textures_to_tiles(BlockRegistry& blocks, const std::string& block_name,
                              const JsonValue& textures, PackLoadReport& report) {
    uint32_t canonical = blocks.canonical_id(block_name);
    if (!blocks.known(block_name)) {
        report.warnings.push_back("blocks.json: unknown block " + block_name);
        return;
    }
    BlockDef def = blocks.def(canonical);
    auto tile_for_path = [&](const std::string& path) -> uint32_t {
        // Tile names in the atlas use the last path component.
        size_t slash = path.find_last_of('/');
        std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
        return blocks.tile_id_for_name(name);
    };
    if (textures.is_string()) {
        uint32_t t = tile_for_path(textures.as_string());
        def.tiles.fill(t);
    } else if (textures.is_object()) {
        auto face = [&](const char* key, Face f) {
            const JsonValue* v = textures.find(key);
            if (v && v->is_string()) def.tiles[static_cast<size_t>(f)] = tile_for_path(v->as_string());
        };
        face("up", Face::PosY);
        face("down", Face::NegY);
        face("side", Face::PosX);
        if (const JsonValue* v = textures.find("north")) face("north", Face::NegZ);
        if (const JsonValue* v = textures.find("south")) face("south", Face::PosZ);
        if (const JsonValue* v = textures.find("west")) face("west", Face::NegX);
        if (const JsonValue* v = textures.find("east")) face("east", Face::PosX);
        // Bare per-face keys (some packs use direction names directly).
        face("north", Face::NegZ);
        face("south", Face::PosZ);
        face("west", Face::NegX);
        face("east", Face::PosX);
        if (!textures.find("side") && !textures.find("up") && !textures.find("down")) {
            // Single-texture object forms: {"texture": "path"}.
            if (const JsonValue* v = textures.find("texture")) {
                if (v->is_string()) def.tiles.fill(tile_for_path(v->as_string()));
            }
        }
    }
    blocks.register_def(def);
}

void parse_blocks_json(const std::string& text, BlockRegistry& blocks, PackLoadReport& report) {
    std::string error;
    auto json = parse_json(text, &error);
    if (!json || !json->is_object()) {
        report.warnings.push_back("blocks.json parse failed: " + error);
        return;
    }
    for (const auto& [block_name, value] : json->as_object()) {
        if (!value.is_object()) continue;
        ++report.block_defs_parsed;
        if (const JsonValue* textures = value.find("textures"))
            blocks_textures_to_tiles(blocks, block_name, *textures, report);
        if (const JsonValue* sound = value.find("sound")) {
            if (sound->is_string() && blocks.known(block_name)) {
                BlockDef def = blocks.def(blocks.canonical_id(block_name));
                def.sound_group = sound->as_string();
                blocks.register_def(def);
            }
        }
        if (const JsonValue* material = value.find("material_instances")) {
            if (material->is_object()) {
                if (const JsonValue* textures = material->find("textures"))
                    blocks_textures_to_tiles(blocks, block_name, *textures, report);
                if (const JsonValue* sound = material->find("sound")) {
                    if (sound->is_string() && blocks.known(block_name)) {
                        BlockDef def = blocks.def(blocks.canonical_id(block_name));
                        def.sound_group = sound->as_string();
                        blocks.register_def(def);
                    }
                }
            }
        }
    }
}

void parse_terrain_texture(const std::string& text, PackLoadReport& report,
                           std::vector<TextureTile>& tiles) {
    std::string error;
    auto json = parse_json(text, &error);
    if (!json || !json->is_object()) {
        report.warnings.push_back("terrain_texture.json parse failed: " + error);
        return;
    }
    const JsonValue* data = json->find("texture_data");
    if (!data || !data->is_object()) return;
    for (const auto& [tile_name, value] : data->as_object()) {
        TextureTile tile;
        tile.name = tile_name;
        if (value.is_string()) {
            tile.path = value.as_string();
        } else if (value.is_object()) {
            if (const JsonValue* path = value.find("textures"))
                tile.path = path->is_string() ? path->as_string() : "";
            if (tile.path.empty()) {
                if (const JsonValue* path = value.find("texture")) {
                    if (path->is_string()) tile.path = path->as_string();
                    else if (path->is_array() && !path->as_array().empty() && path->as_array()[0].is_string())
                        tile.path = path->as_array()[0].as_string();
                }
            }
        } else if (value.is_array() && !value.as_array().empty()) {
            const JsonValue& first = value.as_array().front();
            if (first.is_string()) tile.path = first.as_string();
        }
        if (!tile.path.empty()) tiles.push_back(std::move(tile));
    }
}

void collect_identifiers(const std::string& text, const char* key,
                         std::vector<std::string>& out, PackLoadReport& report) {
    std::string error;
    auto json = parse_json(text, &error);
    if (!json || !json->is_object()) {
        report.warnings.push_back(std::string("parse failed for key ") + key + ": " + error);
        return;
    }
    const JsonValue* section = json->find(key);
    if (!section || !section->is_array()) return;
    for (const auto& item : section->as_array()) {
        if (!item.is_object()) continue;
        const JsonValue* description = item.find("description");
        if (!description || !description->is_object()) continue;
        const JsonValue* identifier = description->find("identifier");
        if (identifier && identifier->is_string()) out.push_back(identifier->as_string());
    }
}

} // namespace

std::optional<PackManifest> parse_pack_manifest(const JsonValue& manifest_json,
                                                std::string* error) {
    const JsonValue* header = manifest_json.find("header");
    if (!header || !header->is_object()) {
        if (error) *error = "manifest missing header object";
        return std::nullopt;
    }
    PackManifest manifest;
    if (const JsonValue* v = header->find("uuid")) manifest.uuid = v->as_string();
    if (manifest.uuid.empty()) {
        if (error) *error = "manifest header missing uuid";
        return std::nullopt;
    }
    if (const JsonValue* v = header->find("version")) manifest.version = parse_version_array(*v);
    if (const JsonValue* v = header->find("min_engine_version"))
        manifest.min_engine_version = parse_version_array(*v);
    if (const JsonValue* v = header->find("name")) manifest.name = v->as_string();
    if (const JsonValue* v = header->find("description")) manifest.description = v->as_string();
    if (const JsonValue* deps = manifest_json.find("dependencies")) {
        if (deps->is_array()) {
            for (const auto& dep : deps->as_array()) {
                if (!dep.is_object()) continue;
                PackDependency dependency;
                if (const JsonValue* v = dep.find("uuid")) dependency.uuid = v->as_string();
                if (const JsonValue* v = dep.find("version"))
                    dependency.version = parse_version_array(*v);
                if (!dependency.uuid.empty()) manifest.dependencies.push_back(dependency);
            }
        }
    }
    return manifest;
}

std::vector<DiscoveredPack> discover_packs(const fs::path& directory) {
    std::vector<DiscoveredPack> packs;
    std::error_code ec;
    if (!fs::is_directory(directory, ec)) return packs;
    for (const auto& entry : fs::directory_iterator(directory, ec)) {
        if (ec) break;
        DiscoveredPack pack;
        pack.location = entry.path();
        if (entry.is_directory()) {
            auto manifest_path = entry.path() / "manifest.json";
            auto text = read_file_text(manifest_path);
            if (!text) {
                pack.error = "missing manifest.json";
                packs.push_back(std::move(pack));
                continue;
            }
            std::string parse_error;
            auto json = parse_json(*text, &parse_error);
            if (!json) { pack.error = "manifest parse: " + parse_error; packs.push_back(std::move(pack)); continue; }
            auto manifest = parse_pack_manifest(*json, &pack.error);
            if (!manifest) { packs.push_back(std::move(pack)); continue; }
            pack.manifest = *manifest;
            pack.manifest_ok = true;
            packs.push_back(std::move(pack));
        } else if (entry.is_regular_file() && is_archive_name(entry.path())) {
            pack.is_archive = true;
            auto bytes = read_file_bytes(entry.path(), 256ull << 20);
            if (!bytes) { pack.error = "archive unreadable or too large"; packs.push_back(std::move(pack)); continue; }
            pack.archive_bytes = *bytes;
            pack.manifest = manifest_from_archive(*bytes, pack.manifest_ok, pack.error);
            packs.push_back(std::move(pack));
        }
    }
    std::sort(packs.begin(), packs.end(), [](const DiscoveredPack& a, const DiscoveredPack& b) {
        return a.location.string() < b.location.string();
    });
    return packs;
}

std::vector<const DiscoveredPack*> order_pack_stack(
    const std::vector<DiscoveredPack>& packs,
    std::vector<std::pair<std::string, std::string>>& missing) {
    std::unordered_map<std::string, const DiscoveredPack*> by_uuid;
    for (const auto& pack : packs)
        if (pack.manifest_ok) by_uuid[pack.manifest.uuid] = &pack;
    std::vector<const DiscoveredPack*> ordered;
    std::set<std::string> visited;
    std::set<std::string> in_stack;
    std::function<void(const DiscoveredPack*)> visit = [&](const DiscoveredPack* pack) {
        if (!pack || visited.count(pack->manifest.uuid)) return;
        if (in_stack.count(pack->manifest.uuid)) return; // cycle: break deterministically
        in_stack.insert(pack->manifest.uuid);
        for (const auto& dep : pack->manifest.dependencies) {
            auto it = by_uuid.find(dep.uuid);
            if (it == by_uuid.end()) {
                missing.emplace_back(dep.uuid, pack->manifest.name.empty() ? pack->manifest.uuid : pack->manifest.name);
            } else {
                visit(it->second);
            }
        }
        in_stack.erase(pack->manifest.uuid);
        visited.insert(pack->manifest.uuid);
        ordered.push_back(pack);
    };
    for (const auto& pack : packs)
        if (pack.manifest_ok) visit(&pack);
    // Invalid packs are appended last so callers can surface them.
    for (const auto& pack : packs)
        if (!pack.manifest_ok) ordered.push_back(&pack);
    return ordered;
}

bool AtlasPacker::pack() {
    rects_.clear();
    width_ = 0;
    height_ = 0;
    uint32_t x = 0, y = 0, shelf_h = 0;
    for (const auto& tile : tiles_) {
        uint32_t w = std::max(1u, tile.width);
        uint32_t h = std::max(1u, tile.height);
        if (w > max_width_) return false;
        if (x + w > max_width_) {
            x = 0;
            y += shelf_h + padding_;
            shelf_h = 0;
        }
        TileRect rect;
        rect.x = x;
        rect.y = y;
        rect.w = w;
        rect.h = h;
        rects_[tile.name] = rect;
        x += w + padding_;
        shelf_h = std::max(shelf_h, h);
        width_ = std::max(width_, x > 0 ? x - padding_ : 0u);
        height_ = y + shelf_h;
    }
    // Convert pixel rects to UVs (v origin at bottom for Vulkan).
    for (auto& [name, rect] : rects_) {
        (void)name;
        rect.u0 = width_ ? static_cast<float>(rect.x) / static_cast<float>(width_) : 0.0f;
        rect.u1 = width_ ? static_cast<float>(rect.x + rect.w) / static_cast<float>(width_) : 0.0f;
        if (height_) {
            rect.v1 = 1.0f - static_cast<float>(rect.y) / static_cast<float>(height_);
            rect.v0 = 1.0f - static_cast<float>(rect.y + rect.h) / static_cast<float>(height_);
        }
    }
    return true;
}

const TileRect* AtlasPacker::rect_for(const std::string& name) const {
    auto it = rects_.find(name);
    return it == rects_.end() ? nullptr : &it->second;
}

PackLoadReport PackAssets::load_directory(const fs::path& root, BlockRegistry& blocks,
                                          AtlasPacker& atlas) {
    auto read_text = [&](const std::string& relative) -> std::optional<std::string> {
        return read_file_text(root / relative);
    };
    auto read_binary = [&](const std::string& relative) -> std::optional<std::vector<uint8_t>> {
        return read_file_bytes(root / relative, 64ull << 20);
    };
    return load_from_reader(read_text, read_binary, blocks, atlas);
}

PackLoadReport PackAssets::load_archive(const std::vector<uint8_t>& bytes, BlockRegistry& blocks,
                                        AtlasPacker& atlas) {
    ZipReader zip;
    PackLoadReport report;
    if (!zip.open(bytes)) {
        report.warnings.push_back("archive unreadable");
        return report;
    }
    // Resolve a possible single top-level folder prefix.
    std::string prefix;
    for (const auto& entry : zip.entries()) {
        if (entry.name == "manifest.json") { prefix.clear(); break; }
        size_t slash = entry.name.find('/');
        if (slash != std::string::npos) {
            std::string candidate = entry.name;
            if (candidate.substr(slash + 1) == "manifest.json") { prefix = candidate.substr(0, slash + 1); break; }
        }
    }
    auto read_text = [&](const std::string& relative) -> std::optional<std::string> {
        return zip.read_text(prefix + relative);
    };
    auto read_binary = [&](const std::string& relative) -> std::optional<std::vector<uint8_t>> {
        return zip.read_entry(prefix + relative);
    };
    return load_from_reader(read_text, read_binary, blocks, atlas);
}

PackLoadReport PackAssets::load_from_reader(
    const std::function<std::optional<std::string>(const std::string&)>& read_text_file,
    const std::function<std::optional<std::vector<uint8_t>>(const std::string&)>& read_binary_file,
    BlockRegistry& blocks, AtlasPacker& atlas) {
    PackLoadReport report;
    geometries_.clear();
    animations_.clear();
    sounds_.clear();
    tiles_.clear();

    if (auto text = read_text_file("blocks/blocks.json"))
        parse_blocks_json(*text, blocks, report);

    if (auto text = read_text_file("textures/terrain_texture.json")) {
        parse_terrain_texture(*text, report, tiles_);
        for (const auto& tile : tiles_) {
            // Resolve pixel size from the PNG header when present.
            auto png = read_binary_file(tile.path + ".png");
            if (!png) png = read_binary_file(tile.path);
            if (png) {
                if (auto info = read_png_info(png->data(), png->size())) {
                    TextureTile sized = tile;
                    sized.width = info->width;
                    sized.height = info->height;
                    atlas.add_tile(sized);
                } else {
                    atlas.add_tile(tile);
                }
            } else {
                atlas.add_tile(tile);
            }
            blocks.tile_id_for_name(tile.name);
            ++report.tiles_registered;
        }
    }

    // Identifier inventories (models/animations/sounds content).
    // Directory traversal is the caller's archive/directory listing;
    // here we probe the conventional paths and accept single-file packs.
    if (auto text = read_text_file("models/entity/geometry.json")) {
        size_t before = geometries_.size();
        collect_identifiers(*text, "minecraft:geometry", geometries_, report);
        report.geometries_seen += geometries_.size() - before;
    }
    if (auto text = read_text_file("animations/animation.json")) {
        collect_identifiers(*text, "animations", animations_, report);
    }
    if (auto text = read_text_file("sounds/sound_definitions.json")) {
        std::string error;
        if (auto json = parse_json(*text, &error)) {
            if (const JsonValue* defs = json->find("sound_definitions")) {
                if (defs->is_object())
                    for (const auto& [name, v] : defs->as_object()) {
                        (void)v;
                        sounds_.push_back(name);
                    }
            }
        } else {
            report.warnings.push_back("sound_definitions parse failed: " + error);
        }
    }
    return report;
}

} // namespace obsidian
