#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace obsidian::render {

inline constexpr int kTileSize = 16;
inline constexpr int kAtlasCols = 16;
inline constexpr int kAtlasRows = 16;
inline constexpr int kAtlasSize = kTileSize * kAtlasCols;

struct TileUV {
    float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
};

class Atlas {
public:
    Atlas();
    // Returns tile index for a Bedrock texture path or short tile name.
    uint16_t tile(const std::string& name) const;
    TileUV uv(uint16_t index) const;
    const std::vector<uint8_t>& pixels() const { return pixels_; } // RGBA8 kAtlasSize^2
    void uploadDirty(bool v) { dirty_ = v; }
    bool dirty() const { return dirty_; }

    // Loads PNGs from a Bedrock resource pack ZIP (textures/block/*.png).
    size_t loadResourcePack(const std::vector<uint8_t>& zipBytes);

private:
    void generateProcedural();
    uint16_t addTile(const std::string& name);
    void writeTile(uint16_t index, const std::vector<uint8_t>& rgba);

    std::vector<uint8_t> pixels_;
    std::unordered_map<std::string, uint16_t> names_;
    uint16_t nextTile_ = 0;
    bool dirty_ = true;
};

// Default Bedrock-style texture name for a block identifier and face.
std::string textureNameFor(const std::string& blockName, int face); // 0 bottom, 1 top, 2 side

} // namespace obsidian::render
