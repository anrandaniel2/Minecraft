// =============================================================================
// OBSIDIAN - Resource pack management
// -----------------------------------------------------------------------------
// Loads and indexes resource packs (.mcpack archives and loose pack
// directories). A pack.mcpack is a zlib-compressed archive containing a
// pack.mcmeta JSON manifest and PNG textures; the client inflates the
// archive, parses the manifest, decodes textures with the native PNG
// decoder, and exposes them through a texture atlas registry.
// =============================================================================
#pragma once

#include "resources/png_image.h"
#include "ui/json/json_value.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace obsidian::resources {

struct PackManifest {
    std::string name;
    std::string description;
    int version[2] = {0, 0};
    std::string packType; // "client" / "server"
};

// A loaded texture: full RGBA pixels plus the logical size in atlas pixels.
struct PackTexture {
    std::string path;      // e.g. "textures/blocks/stone"
    PngImage image;
};

// A resource pack: manifest + indexed textures.
class ResourcePack {
public:
    // Load a loose pack from a directory root (pack.mcmeta + textures/...).
    bool load_directory(const std::string& root);

    // Load a .mcpack archive (zlib-compressed tar-like layout: entries
    // separated by length-prefixed names).
    bool load_mcpack(const uint8_t* data, size_t size);

    // Parse a pack.mcmeta JSON text.
    bool load_manifest(const std::string& jsonText);

    bool valid() const { return valid_; }
    const PackManifest& manifest() const { return manifest_; }

    const PackTexture* find_texture(const std::string& path) const;
    const std::map<std::string, PackTexture>& textures() const { return textures_; }

private:
    bool index_texture(const std::string& path, const uint8_t* png, size_t size);

    PackManifest manifest_;
    std::map<std::string, PackTexture> textures_;
    bool valid_ = false;
};

} // namespace obsidian::resources
