#include "render/Atlas.h"
#include "core/Log.h"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include "miniz.h"
#include "miniz_zip.h"

#include <algorithm>
#include <cstring>

namespace obsidian::render {
namespace {

uint32_t hash2(int x, int y, uint32_t seed) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float noise(int x, int y, uint32_t seed) {
    return float(hash2(x, y, seed) & 0xffff) / 65535.0f;
}

struct Palette {
    uint8_t base[3];
    uint8_t dark[3];
    uint8_t light[3];
    uint32_t seed;
    bool grass = false;
    bool leaves = false;
    bool ore = false;
    bool wood = false;
    bool planks = false;
    bool stone = false;
    bool water = false;
    bool lava = false;
    bool brick = false;
    bool glass = false;
};

uint32_t colorKey(const std::string& name) {
    uint32_t h = 2166136261u;
    for (char c : name) { h ^= uint8_t(c); h *= 16777619u; }
    return h;
}

std::vector<uint8_t> generateTile(const std::string& name) {
    std::vector<uint8_t> rgba(kTileSize * kTileSize * 4, 255);
    Palette p{};
    p.seed = colorKey(name);
    auto setBase = [&](uint8_t r, uint8_t g, uint8_t b) {
        p.base[0] = r; p.base[1] = g; p.base[2] = b;
        for (int i = 0; i < 3; ++i) {
            p.dark[i] = uint8_t(r * 0.78f);
            p.light[i] = uint8_t(std::min(255, int(r * 1.16f)));
        }
    };
    setBase(128, 128, 128);
    if (name.find("grass_block_top") != std::string::npos) { setBase(112, 171, 71); p.grass = true; }
    else if (name.find("grass_block_side") != std::string::npos) { setBase(134, 96, 67); p.grass = true; }
    else if (name.find("dirt") != std::string::npos) { setBase(134, 96, 67); }
    else if (name.find("stone") != std::string::npos && name.find("cobble") == std::string::npos) { setBase(126, 126, 126); p.stone = true; }
    else if (name.find("cobblestone") != std::string::npos || name.find("stone_brick") != std::string::npos) { setBase(122, 122, 122); p.brick = true; }
    else if (name.find("ore") != std::string::npos) { setBase(126, 126, 126); p.stone = true; p.ore = true; }
    else if (name.find("leaves") != std::string::npos) { setBase(62, 133, 45); p.leaves = true; }
    else if (name.find("sand") != std::string::npos) { setBase(219, 207, 159); }
    else if (name.find("gravel") != std::string::npos) { setBase(136, 132, 130); }
    else if (name.find("log") != std::string::npos || name.find("wood") != std::string::npos) { setBase(107, 85, 52); p.wood = true; }
    else if (name.find("planks") != std::string::npos) { setBase(169, 137, 88); p.planks = true; }
    else if (name.find("water") != std::string::npos) { setBase(47, 97, 211); p.water = true; }
    else if (name.find("lava") != std::string::npos) { setBase(232, 112, 25); p.lava = true; }
    else if (name.find("snow") != std::string::npos) { setBase(242, 247, 248); }
    else if (name.find("bedrock") != std::string::npos) { setBase(58, 58, 58); p.stone = true; }
    else if (name.find("brick") != std::string::npos) { setBase(150, 96, 72); p.brick = true; }
    else if (name.find("glass") != std::string::npos) { setBase(200, 230, 240); p.glass = true; }
    else if (name.find("glowstone") != std::string::npos) { setBase(236, 199, 113); }
    else if (name.find("netherrack") != std::string::npos) { setBase(118, 63, 63); }
    else if (name.find("obsidian") != std::string::npos) { setBase(24, 18, 38); p.stone = true; }
    else if (name.find("coal") != std::string::npos) { setBase(126, 126, 126); p.ore = true; p.base[0] = 40; p.base[1] = 40; p.base[2] = 40; }
    else if (name.find("diamond") != std::string::npos) { setBase(126, 126, 126); p.ore = true; p.light[0] = 75; p.light[1] = 225; p.light[2] = 220; }
    else if (name.find("gold") != std::string::npos) { setBase(126, 126, 126); p.ore = true; p.light[0] = 250; p.light[1] = 215; p.light[2] = 70; }
    else if (name.find("iron") != std::string::npos) { setBase(126, 126, 126); p.ore = true; p.light[0] = 215; p.light[1] = 180; p.light[2] = 150; }

    for (int y = 0; y < kTileSize; ++y) {
        for (int x = 0; x < kTileSize; ++x) {
            float n = noise(x, y, p.seed);
            const uint8_t* col = p.base;
            if (n < 0.28f) col = p.dark;
            else if (n > 0.78f) col = p.light;
            uint8_t r = col[0], g = col[1], b = col[2], a = 255;
            if (p.grass && name.find("grass_block_side") != std::string::npos && y < 4 + int(noise(x, 0, p.seed + 7) * 3)) {
                r = 104; g = 165; b = 66;
            }
            if (p.planks) {
                if (y % 4 == 0 || (x + (y / 4) * 7) % 16 == 0) { r = p.dark[0]; g = p.dark[1]; b = p.dark[2]; }
            }
            if (p.wood && name.find("log_top") == std::string::npos) {
                if ((x % 4 == 0) ^ (y % 7 == 0)) { r = p.dark[0]; g = p.dark[1]; b = p.dark[2]; }
            }
            if (p.brick && (y % 4 == 0 || (x + (y / 4) * 8) % 16 == 0)) {
                r = p.dark[0]; g = p.dark[1]; b = p.dark[2];
            }
            if (p.leaves && n < 0.18f) a = 0;
            if (p.glass) {
                a = 120;
                if (x == 0 || y == 0 || x == 15 || y == 15) { r = 225; g = 240; b = 250; a = 215; }
            }
            if (p.water) { a = 175; r = uint8_t(p.base[0] + int(n * 22)); g = uint8_t(p.base[1] + int(n * 24)); }
            if (p.lava) { r = uint8_t(215 + int(n * 40)); g = uint8_t(85 + int(n * 85)); b = 20; }
            if (p.ore && n > 0.86f) { r = p.light[0]; g = p.light[1]; b = p.light[2]; }
            size_t o = size_t((y * kTileSize + x) * 4);
            rgba[o] = r; rgba[o + 1] = g; rgba[o + 2] = b; rgba[o + 3] = a;
        }
    }
    return rgba;
}

std::string shortName(const std::string& s) {
    size_t p = s.find_last_of('/');
    std::string base = p == std::string::npos ? s : s.substr(p + 1);
    if (base.size() > 4 && base.substr(base.size() - 4) == ".png") base.resize(base.size() - 4);
    return base;
}

} // namespace

Atlas::Atlas() : pixels_(size_t(kAtlasSize * kAtlasSize) * 4, 0) {
    generateProcedural();
}

uint16_t Atlas::addTile(const std::string& name) {
    auto it = names_.find(name);
    if (it != names_.end()) return it->second;
    if (nextTile_ >= kAtlasCols * kAtlasRows) return 0;
    uint16_t idx = nextTile_++;
    names_[name] = idx;
    writeTile(idx, generateTile(name));
    return idx;
}

void Atlas::writeTile(uint16_t index, const std::vector<uint8_t>& rgba) {
    if (index >= kAtlasCols * kAtlasRows || rgba.size() != size_t(kTileSize * kTileSize * 4)) return;
    int tx = (index % kAtlasCols) * kTileSize;
    int ty = (index / kAtlasCols) * kTileSize;
    for (int y = 0; y < kTileSize; ++y) {
        size_t dst = size_t(((ty + y) * kAtlasSize + tx) * 4);
        size_t src = size_t(y * kTileSize * 4);
        std::memcpy(pixels_.data() + dst, rgba.data() + src, size_t(kTileSize * 4));
    }
    dirty_ = true;
}

uint16_t Atlas::tile(const std::string& name) const {
    std::string s = shortName(name);
    auto it = names_.find(s);
    if (it != names_.end()) return it->second;
    if (s.find("grass_block") != std::string::npos) return names_.at("dirt");
    if (s.find("leaves") != std::string::npos) return names_.at("oak_leaves");
    if (s.find("water") != std::string::npos) return names_.at("water");
    if (s.find("lava") != std::string::npos) return names_.at("lava");
    if (s.find("stone") != std::string::npos) return names_.at("stone");
    if (s.find("planks") != std::string::npos) return names_.at("oak_planks");
    if (s.find("log") != std::string::npos) return names_.at("oak_log");
    if (s.find("sand") != std::string::npos) return names_.at("sand");
    if (s.find("ore") != std::string::npos) return names_.at("stone");
    return names_.at("stone");
}

TileUV Atlas::uv(uint16_t index) const {
    if (index >= kAtlasCols * kAtlasRows) index = 0;
    int tx = index % kAtlasCols, ty = index / kAtlasCols;
    float pad = 0.15f;
    float u0 = (float(tx * kTileSize) + pad) / kAtlasSize;
    float v0 = (float(ty * kTileSize) + pad) / kAtlasSize;
    float u1 = (float((tx + 1) * kTileSize) - pad) / kAtlasSize;
    float v1 = (float((ty + 1) * kTileSize) - pad) / kAtlasSize;
    return {u0, v0, u1, v1};
}

void Atlas::generateProcedural() {
    const char* kNames[] = {
        "grass_block_top", "grass_block_side", "dirt", "stone", "cobblestone",
        "oak_log", "oak_log_top", "oak_planks", "oak_leaves", "sand", "gravel",
        "water", "lava", "snow", "bedrock", "bricks", "glass", "glowstone",
        "netherrack", "obsidian", "coal_ore", "diamond_ore", "gold_ore", "iron_ore",
        "stone_bricks", "sandstone", "sandstone_top", "spruce_planks", "spruce_log",
        "birch_log", "birch_planks", "birch_leaves", "spruce_leaves", "ice",
        "clay", "mud", "moss_block", "nether_bricks", "end_stone", "quartz_block",
        "red_wool", "blue_wool", "white_wool", "black_wool", "green_wool",
        "dead_bush", "dandelion", "poppy", "sapling", "torch", "crafting_table_top",
        "furnace_front", "chest", "pumpkin_top", "jack_o_lantern", "tnt_side",
        "prismarine", "dark_prismarine", "sea_lantern", "magma_block", "shroomlight"
    };
    for (const char* n : kNames) addTile(n);
}

size_t Atlas::loadResourcePack(const std::vector<uint8_t>& zipBytes) {
    mz_zip_archive zip{};
    if (!mz_zip_reader_init_mem(&zip, zipBytes.data(), zipBytes.size(), 0)) return 0;
    size_t loaded = 0;
    mz_uint count = mz_zip_reader_get_num_files(&zip);
    for (mz_uint i = 0; i < count && nextTile_ < kAtlasCols * kAtlasRows; ++i) {
        char path[512];
        if (!mz_zip_reader_get_filename(&zip, i, path, sizeof(path))) continue;
        std::string p(path);
        if (p.find("textures/block/") == std::string::npos &&
            p.find("textures/blocks/") == std::string::npos) continue;
        std::string name = shortName(p);
        mz_zip_archive_file_stat stat{};
        if (!mz_zip_reader_file_stat(&zip, i, &stat) || stat.m_uncomp_size > 8 * 1024 * 1024) continue;
        std::vector<uint8_t> png(size_t(stat.m_uncomp_size));
        if (!mz_zip_reader_extract_to_mem(&zip, i, png.data(), png.size(), 0)) continue;
        int w = 0, h = 0, ch = 0;
        uint8_t* img = stbi_load_from_memory(png.data(), int(png.size()), &w, &h, &ch, 4);
        if (!img) continue;
        std::vector<uint8_t> rgba(size_t(kTileSize * kTileSize * 4));
        for (int y = 0; y < kTileSize; ++y) {
            int sy = std::min(h - 1, y * h / kTileSize);
            for (int x = 0; x < kTileSize; ++x) {
                int sx = std::min(w - 1, x * w / kTileSize);
                size_t src = size_t((sy * w + sx) * 4);
                size_t dst = size_t((y * kTileSize + x) * 4);
                std::memcpy(rgba.data() + dst, img + src, 4);
            }
        }
        stbi_image_free(img);
        uint16_t idx = names_.count(name) ? names_[name] : addTile(name);
        writeTile(idx, rgba);
        ++loaded;
    }
    mz_zip_reader_end(&zip);
    if (loaded) Log::info("Loaded " + std::to_string(loaded) + " block textures from resource pack");
    return loaded;
}

std::string textureNameFor(const std::string& blockName, int face) {
    std::string id = blockName.find(':') == std::string::npos ? "minecraft:" + blockName : blockName;
    std::string shortId = id.substr(id.find(':') + 1);
    if (shortId == "grass_block") return face == 1 ? "grass_block_top" : face == 0 ? "dirt" : "grass_block_side";
    if (shortId == "oak_log" || shortId == "birch_log" || shortId == "spruce_log" ||
        shortId == "jungle_log" || shortId == "acacia_log" || shortId == "dark_oak_log" ||
        shortId == "cherry_log" || shortId == "mangrove_log") {
        return face == 1 || face == 0 ? shortId + "_top" : shortId;
    }
    if (shortId == "pumpkin" || shortId == "carved_pumpkin") return face == 1 ? "pumpkin_top" : shortId;
    if (shortId == "sandstone") return face == 1 ? "sandstone_top" : "sandstone";
    if (shortId == "furnace" || shortId == "lit_furnace") return face == 2 ? "furnace_front" : "stone";
    if (shortId == "fire" || shortId == "lava" || shortId == "water") return shortId;
    return shortId;
}

} // namespace obsidian::render
