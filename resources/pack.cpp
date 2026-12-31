#include "resources/pack.h"

#include "resources/compression.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>

namespace obsidian::resources {
namespace {

constexpr std::size_t kMaxPackBytes = 128 * 1024 * 1024;
constexpr std::size_t kMaxPackEntries = 4096;

std::uint16_t u16(const std::uint8_t* p) { return static_cast<std::uint16_t>(p[0] | (p[1] << 8)); }
std::uint32_t u32(const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

bool read_file(const std::filesystem::path& path, std::vector<std::uint8_t>& output, std::string* error) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size > kMaxPackBytes) { if (error) *error = "pack file is too large or unreadable"; return false; }
    std::ifstream input(path, std::ios::binary);
    if (!input) { if (error) *error = "could not open pack file"; return false; }
    output.resize(static_cast<std::size_t>(size));
    if (size && !input.read(reinterpret_cast<char*>(output.data()), static_cast<std::streamsize>(size))) {
        if (error) *error = "could not read pack file";
        return false;
    }
    return true;
}

bool safe_name(const std::string& name) {
    if (name.empty() || name.front() == '/' || name.find('\\') != std::string::npos) return false;
    std::size_t start = 0;
    while (start <= name.size()) {
        const auto end = name.find('/', start);
        const auto part = name.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (part == ".." || part.empty()) return false;
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return true;
}

bool parse_manifest_file(const ResourcePack& pack, const std::string& path, PackManifest& manifest,
                         std::string* error) {
    const auto* bytes = pack.read(path);
    if (!bytes) { if (error) *error = "manifest is missing"; return false; }
    return validate_manifest(*bytes, manifest, error);
}

} // namespace

const std::vector<std::uint8_t>* ResourcePack::read(const std::string& path) const {
    if (!safe_name(path)) return nullptr;
    const auto it = files.find(path);
    return it == files.end() ? nullptr : &it->second;
}

std::string ResourcePack::text(const std::string& path) const {
    const auto* bytes = read(path);
    return bytes ? std::string(bytes->begin(), bytes->end()) : std::string{};
}

bool validate_manifest(const std::vector<std::uint8_t>& bytes, PackManifest& manifest, std::string* error) {
    JsonValue root;
    JsonParser parser(bytes.data(), bytes.size());
    if (!parser.parse(root, error)) return false;
    if (root.type != JsonValue::Type::Object) { if (error) *error = "manifest root must be an object"; return false; }
    const auto* header = root.get("header");
    const auto* modules = root.get("modules");
    if (!header || header->type != JsonValue::Type::Object || !modules || modules->type != JsonValue::Type::Array ||
        modules->array.empty()) {
        if (error) *error = "manifest requires header and modules";
        return false;
    }
    const auto* name = header->get("name");
    const auto* version = header->get("version");
    if (!name || name->type != JsonValue::Type::String || !version || version->type != JsonValue::Type::Array ||
        version->array.size() != 3) {
        if (error) *error = "manifest header requires name and three version numbers";
        return false;
    }
    for (const auto& component : version->array) {
        if (component.type != JsonValue::Type::Number || component.number < 0.0 ||
            component.number > static_cast<double>(std::numeric_limits<int>::max()) ||
            std::floor(component.number) != component.number) {
            if (error) *error = "manifest version components must be non-negative integers";
            return false;
        }
    }
    manifest.name = name->text;
    manifest.version = {static_cast<int>(version->array[0].number), static_cast<int>(version->array[1].number),
                        static_cast<int>(version->array[2].number)};
    if (const auto* description = header->get("description"); description && description->type == JsonValue::Type::String)
        manifest.description = description->text;
    manifest.type.clear();
    for (const auto& module : modules->array) {
        if (module.type != JsonValue::Type::Object) { if (error) *error = "invalid module"; return false; }
        const auto* type = module.get("type");
        if (!type || type->type != JsonValue::Type::String) { if (error) *error = "module requires type"; return false; }
        if (type->text == "resources" || type->text == "data_pack") manifest.type = type->text;
    }
    if (manifest.type.empty()) { if (error) *error = "no resources or data_pack module"; return false; }
    return true;
}

bool PackManager::load_directory(const std::filesystem::path& path, ResourcePack& pack, std::string* error) {
    pack = {};
    pack.path = path;
    std::error_code ec;
    if (!std::filesystem::is_directory(path, ec)) { if (error) *error = "not a pack directory"; return false; }
    std::size_t count = 0;
    for (std::filesystem::recursive_directory_iterator it(path, ec), end; it != end; it.increment(ec)) {
        if (ec) { if (error) *error = "could not traverse pack directory"; return false; }
        if (!it->is_regular_file(ec) || ec) continue;
        const auto relative = std::filesystem::relative(it->path(), path, ec).generic_string();
        if (ec || !safe_name(relative) || ++count > kMaxPackEntries) { if (error) *error = "unsafe pack path or too many entries"; return false; }
        std::vector<std::uint8_t> bytes;
        if (!read_file(it->path(), bytes, error)) return false;
        pack.files[relative] = std::move(bytes);
    }
    std::string manifest_path = "manifest.json";
    if (!pack.files.count(manifest_path)) {
        for (const auto& [name, bytes] : pack.files) {
            if (name.size() > 14 && name.ends_with("/manifest.json")) {
                if (manifest_path != "manifest.json") { if (error) *error = "multiple pack manifests"; return false; }
                manifest_path = name;
            }
        }
    }
    if (!parse_manifest_file(pack, manifest_path, pack.manifest, error)) return false;
    return true;
}

bool PackManager::load_zip(const std::filesystem::path& path, ResourcePack& pack, std::string* error) {
    pack = {};
    pack.path = path;
    std::vector<std::uint8_t> bytes;
    if (!read_file(path, bytes, error)) return false;
    if (bytes.size() < 22) { if (error) *error = "ZIP file is too small"; return false; }
    std::size_t eocd = std::string::npos;
    const auto lower = bytes.size() > 65557 ? bytes.size() - 65557 : 0;
    for (std::size_t i = bytes.size() - 22;; --i) {
        if (u32(bytes.data() + i) == 0x06054b50) { eocd = i; break; }
        if (i == lower) break;
    }
    if (eocd == std::string::npos) { if (error) *error = "ZIP end record not found"; return false; }
    const auto entries = u16(bytes.data() + eocd + 10);
    const auto central_size = u32(bytes.data() + eocd + 12);
    const auto central_offset = u32(bytes.data() + eocd + 16);
    if (entries > kMaxPackEntries || central_offset > bytes.size() || central_size > bytes.size() - central_offset) {
        if (error) *error = "invalid ZIP central directory";
        return false;
    }
    std::size_t cursor = central_offset;
    for (std::size_t entry = 0; entry < entries; ++entry) {
        if (cursor + 46 > bytes.size() || u32(bytes.data() + cursor) != 0x02014b50) {
            if (error) *error = "invalid ZIP central entry";
            return false;
        }
        const auto flags = u16(bytes.data() + cursor + 8);
        const auto method = u16(bytes.data() + cursor + 10);
        const auto expected_crc = u32(bytes.data() + cursor + 16);
        const auto compressed_size = u32(bytes.data() + cursor + 20);
        const auto uncompressed_size = u32(bytes.data() + cursor + 24);
        const auto name_length = u16(bytes.data() + cursor + 28);
        const auto extra_length = u16(bytes.data() + cursor + 30);
        const auto comment_length = u16(bytes.data() + cursor + 32);
        const auto local_offset = u32(bytes.data() + cursor + 42);
        const auto total = 46ull + name_length + extra_length + comment_length;
        if (cursor + total > bytes.size() || uncompressed_size > kMaxPackBytes) {
            if (error) *error = "invalid ZIP entry bounds";
            return false;
        }
        const std::string name(reinterpret_cast<const char*>(bytes.data() + cursor + 46), name_length);
        cursor += total;
        if (name.ends_with('/')) continue;
        const auto local = static_cast<std::size_t>(local_offset);
        if ((flags & 1u) != 0 || !safe_name(name) || local > bytes.size() ||
            bytes.size() - local < 30 || u32(bytes.data() + local) != 0x04034b50) {
            if (error) *error = "unsafe, encrypted, or invalid ZIP local entry";
            return false;
        }
        const auto local_name = u16(bytes.data() + local + 26);
        const auto local_extra = u16(bytes.data() + local + 28);
        const auto data_offset = local + 30 + local_name + local_extra;
        if (data_offset > bytes.size() || compressed_size > bytes.size() - data_offset) {
            if (error) *error = "truncated ZIP entry data";
            return false;
        }
        std::vector<std::uint8_t> compressed(bytes.begin() + data_offset,
                                             bytes.begin() + data_offset + compressed_size);
        std::vector<std::uint8_t> output;
        if (method == 0) output = std::move(compressed);
        else if (method == 8) {
            if (!inflate_raw(compressed, output, uncompressed_size, error)) return false;
        } else {
            if (error) *error = "unsupported ZIP compression method";
            return false;
        }
        if (output.size() != uncompressed_size || crc32(output.data(), output.size()) != expected_crc) {
            if (error) *error = "ZIP entry size or CRC mismatch for " + name;
            return false;
        }
        pack.files[name] = std::move(output);
    }
    std::string manifest_path = "manifest.json";
    if (!pack.files.count(manifest_path)) {
        for (const auto& [name, data] : pack.files) {
            if (name.size() > 13 && name.ends_with("/manifest.json")) {
                if (manifest_path != "manifest.json") { if (error) *error = "multiple pack manifests"; return false; }
                manifest_path = name;
            }
        }
    }
    return parse_manifest_file(pack, manifest_path, pack.manifest, error);
}

bool PackManager::load(const std::filesystem::path& path, std::string* error) {
    ResourcePack pack;
    std::error_code ec;
    const bool ok = std::filesystem::is_directory(path, ec) ? load_directory(path, pack, error)
                                                           : load_zip(path, pack, error);
    if (!ok) return false;
    packs_.push_back(std::move(pack));
    if (!has_active_) { active_index_ = packs_.size() - 1; has_active_ = true; }
    return true;
}

ResourcePack* PackManager::active() { return has_active_ && active_index_ < packs_.size() ? &packs_[active_index_] : nullptr; }
const ResourcePack* PackManager::active() const { return has_active_ && active_index_ < packs_.size() ? &packs_[active_index_] : nullptr; }
void PackManager::set_active(std::size_t index) {
    if (index < packs_.size()) { active_index_ = index; has_active_ = true; }
    else { active_index_ = 0; has_active_ = false; }
}

} // namespace obsidian::resources
