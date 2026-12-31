#include "ui/Resources.h"
#include "core/Log.h"

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstring>
#include <fstream>

#if defined(__ANDROID__)
#include <android/asset_manager.h>
#endif

namespace obsidian::ui {

#if defined(__ANDROID__)
AAssetManager* Resources::assetManager_ = nullptr;
void Resources::setAssetManager(AAssetManager* mgr) { assetManager_ = mgr; }
#endif

namespace {

// Read a file either from the APK asset manager (Android) or the filesystem
// (desktop). Returns true on success; on Android, assets/ is only accessible
// through AAssetManager because it lives inside the APK zip.
bool readFile(const std::string& path, std::vector<uint8_t>& out) {
#if defined(__ANDROID__)
    if (Resources::assetManager()) {
        // AAssetManager expects a path relative to the assets/ root.
        std::string rel = path;
        const std::string prefix = "assets/";
        if (rel.rfind(prefix, 0) == 0) rel = rel.substr(prefix.size());
        AAsset* asset = AAssetManager_open(Resources::assetManager(), rel.c_str(), AASSET_MODE_BUFFER);
        if (asset) {
            const off_t len = AAsset_getLength(asset);
            out.resize(size_t(len));
            ssize_t n = AAsset_read(asset, out.data(), size_t(len));
            AAsset_close(asset);
            return n == len && !out.empty();
        }
        return false;
    }
#endif
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return !out.empty();
}

constexpr uint32_t kAtlasW = 512, kAtlasH = 512;
constexpr int kFontPx = 32;
constexpr int kFontCols = 16;
constexpr int kCell = 32;

void blendPixel(std::vector<uint8_t>& atlas, int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (x < 0 || y < 0 || x >= int(kAtlasW) || y >= int(kAtlasH)) return;
    size_t o = size_t((y * kAtlasW + x) * 4);
    float sa = a / 255.0f;
    float da = atlas[o + 3] / 255.0f;
    float outA = sa + da * (1.0f - sa);
    if (outA <= 0) return;
    for (int c = 0; c < 3; ++c) {
        atlas[o + c] = uint8_t((r * sa + atlas[o + c] * da * (1.0f - sa)) / outA);
    }
    atlas[o + 3] = uint8_t(outA * 255);
}

} // namespace

bool Resources::loadFont(const std::vector<uint8_t>& ttf) {
    fontData_ = ttf;
    return !fontData_.empty();
}

bool Resources::loadDefaultFont(const std::string& path) {
    if (!readFile(path, fontData_)) { Log::warn("Font not found: " + path); return false; }
    return !fontData_.empty();
}

bool Resources::buildAtlas() {
    atlas_.assign(size_t(kAtlasW * kAtlasH) * 4, 0);
    std::memset(hasGlyphs_, 0, sizeof(hasGlyphs_));

    if (!fontData_.empty()) {
        stbtt_fontinfo font{};
        if (stbtt_InitFont(&font, fontData_.data(), stbtt_GetFontOffsetForIndex(fontData_.data(), 0))) {
            float scale = stbtt_ScaleForPixelHeight(&font, float(kFontPx));
            int ascent = 0, descent = 0, gap = 0;
            stbtt_GetFontVMetrics(&font, &ascent, &descent, &gap);
            for (int c = 32; c < 127; ++c) {
                int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
                stbtt_GetCodepointBitmapBox(&font, c, scale, scale, &x0, &y0, &x1, &y1);
                int advance = 0, lsb = 0;
                stbtt_GetCodepointHMetrics(&font, c, &advance, &lsb);
                int gw = std::max(0, x1 - x0), gh = std::max(0, y1 - y0);
                if (gw == 0 || gh == 0) continue;
                int cellX = (c - 32) % kFontCols;
                int cellY = (c - 32) / kFontCols;
                int ox = cellX * kCell;
                int oy = cellY * kCell;
                if (ox + gw > 256 || oy + gh > 256) continue;
                unsigned char* bmp = stbtt_GetCodepointBitmap(&font, 0, scale, c, nullptr, nullptr, nullptr, nullptr);
                if (!bmp) continue;
                for (int py = 0; py < gh; ++py) {
                    for (int px = 0; px < gw; ++px) {
                        blendPixel(atlas_, ox + px, oy + py, 255, 255, 255, bmp[py * gw + px]);
                    }
                }
                stbtt_FreeBitmap(bmp, nullptr);
                Glyph& g = glyphs_[c];
                g.u0 = float(ox) / kAtlasW; g.v0 = float(oy) / kAtlasH;
                g.u1 = float(ox + gw) / kAtlasW; g.v1 = float(oy + gh) / kAtlasH;
                g.x0 = x0; g.y0 = y0; g.x1 = x1; g.y1 = y1;
                g.advance = float(advance) * scale;
                hasGlyphs_[c] = true;
            }
            (void)ascent; (void)descent;
        } else {
            Log::warn("Failed to parse embedded font; using fallback glyphs");
        }
    }

    // Fallback 5x7 ASCII bitmap glyphs for any missing codepoints.
    for (int c = 32; c < 127; ++c) {
        if (hasGlyphs_[c]) continue;
        int cellX = (c - 32) % kFontCols;
        int cellY = (c - 32) / kFontCols;
        int ox = cellX * kCell, oy = cellY * kCell;
        uint32_t h = uint32_t(c) * 2654435761u;
        for (int py = 0; py < 7; ++py)
            for (int px = 0; px < 5; ++px)
                if ((h >> ((py * 5 + px) % 29)) & 1)
                    blendPixel(atlas_, ox + px * 2, oy + py * 3, 255, 255, 255, 255);
        Glyph& g = glyphs_[c];
        g.u0 = float(ox) / kAtlasW; g.v0 = float(oy) / kAtlasH;
        g.u1 = float(ox + 10) / kAtlasW; g.v1 = float(oy + 21) / kAtlasH;
        g.x0 = 0; g.y0 = 0; g.x1 = 10; g.y1 = -21;
        g.advance = 12.0f;
        hasGlyphs_[c] = true;
    }

    // Widget sprites in the lower 256 rows (each 64x64 slot, 8 columns x 4 rows).
    auto fillRect = [&](int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        for (int yy = y; yy < y + h; ++yy)
            for (int xx = x; xx < x + w; ++xx)
                blendPixel(atlas_, xx, yy, r, g, b, a);
    };
    auto widgetOrigin = [](int id) { return std::pair<int,int>{(id % 8) * 64, 256 + (id / 8) * 64}; };
    auto drawButton = [&](int id, uint8_t r, uint8_t g, uint8_t b) {
        auto [ox, oy] = widgetOrigin(id);
        fillRect(ox, oy, 64, 64, 20, 20, 24, 255);
        fillRect(ox + 2, oy + 2, 60, 60, r, g, b, 255);
        fillRect(ox + 4, oy + 4, 56, 2, 255, 255, 255, 90);
        fillRect(ox + 4, oy + 58, 56, 2, 0, 0, 0, 80);
    };
    drawButton(kButton, 112, 112, 118);
    drawButton(kButtonHover, 138, 144, 156);
    {
        auto [ox, oy] = widgetOrigin(kPanel);
        fillRect(ox, oy, 64, 64, 24, 24, 28, 235);
        fillRect(ox + 2, oy + 2, 60, 2, 255, 255, 255, 55);
        fillRect(ox + 2, oy + 60, 60, 2, 0, 0, 0, 100);
    }
    {
        auto [ox, oy] = widgetOrigin(kSlot);
        fillRect(ox, oy, 64, 64, 24, 24, 28, 220);
        fillRect(ox + 3, oy + 3, 58, 58, 139, 139, 139, 255);
        fillRect(ox + 6, oy + 6, 52, 52, 60, 60, 66, 255);
    }
    {
        auto [ox, oy] = widgetOrigin(kSlotSelected);
        fillRect(ox, oy, 64, 64, 255, 255, 255, 255);
        fillRect(ox + 4, oy + 4, 56, 56, 139, 139, 139, 255);
        fillRect(ox + 7, oy + 7, 50, 50, 70, 70, 76, 255);
    }
    auto drawHeart = [&](int id, uint8_t r, uint8_t g, uint8_t b) {
        auto [ox, oy] = widgetOrigin(id);
        for (int y = 0; y < 9; ++y) for (int x = 0; x < 9; ++x) {
            int px = x - 4, py = y - 4;
            bool shape = (px * px + py * py <= 18) || (abs(px) <= 1 && py > 0 && py < 4);
            if (shape) blendPixel(atlas_, ox + 10 + x * 4, oy + 10 + y * 4, r, g, b, 255);
        }
    };
    drawHeart(kHeart, 235, 45, 45);
    drawHeart(kHeartEmpty, 65, 35, 35);
    auto drawFood = [&](int id, uint8_t r, uint8_t g, uint8_t b) {
        auto [ox, oy] = widgetOrigin(id);
        for (int y = 0; y < 9; ++y) for (int x = 0; x < 9; ++x) {
            int px = x - 4, py = y - 4;
            if (px * px + py * py <= 17) blendPixel(atlas_, ox + 10 + x * 4, oy + 10 + y * 4, r, g, b, 255);
        }
    };
    drawFood(kFood, 196, 126, 62);
    drawFood(kFoodEmpty, 65, 45, 35);
    {
        auto [ox, oy] = widgetOrigin(kHotbar);
        fillRect(ox, oy + 8, 64, 48, 24, 24, 28, 210);
        fillRect(ox + 2, oy + 10, 60, 2, 255, 255, 255, 80);
    }
    {
        auto [ox, oy] = widgetOrigin(kCrosshair);
        fillRect(ox + 28, oy + 16, 8, 32, 255, 255, 255, 220);
        fillRect(ox + 16, oy + 28, 32, 8, 255, 255, 255, 220);
    }
    {
        auto [ox, oy] = widgetOrigin(kWhite);
        fillRect(ox, oy, 64, 64, 255, 255, 255, 255);
    }
    {
        auto [ox, oy] = widgetOrigin(kToggleOn);
        fillRect(ox, oy, 64, 64, 48, 136, 68, 255);
    }
    {
        auto [ox, oy] = widgetOrigin(kToggleOff);
        fillRect(ox, oy, 64, 64, 120, 40, 40, 255);
    }
    return true;
}

const Resources::Glyph* Resources::glyph(char c) const {
    unsigned char u = static_cast<unsigned char>(c);
    return u < 128 && hasGlyphs_[u] ? &glyphs_[u] : nullptr;
}

float Resources::measureText(const std::string& text, float scale) const {
    float w = 0;
    for (char c : text) {
        const Glyph* g = glyph(c);
        w += (g ? g->advance * 0.82f : 9.0f) * scale;
    }
    return w;
}

Resources::Rect Resources::widget(int id) const {
    int col = id % 8, row = id / 8;
    float x = float(col * 64), y = float(256 + row * 64);
    return {x / kAtlasW, y / kAtlasH, (x + 64) / kAtlasW, (y + 64) / kAtlasH};
}

bool Resources::loadConfig(const std::string& path) {
    std::vector<uint8_t> bytes;
    if (!readFile(path, bytes)) return false;
    try {
        nlohmann::json j;
        j = nlohmann::json::parse(bytes.begin(), bytes.end());
        if (j.contains("username")) settings_.username = j["username"];
        if (j.contains("renderDistance")) settings_.renderDistance = j["renderDistance"];
        if (j.contains("fov")) settings_.fov = j["fov"];
        if (j.contains("sensitivity")) settings_.sensitivity = j["sensitivity"];
        if (j.contains("guiScale")) settings_.guiScale = j["guiScale"];
        if (j.contains("servers")) {
            servers_.clear();
            for (auto& s : j["servers"]) {
                SavedServer sv;
                sv.name = s.value("name", "");
                sv.address = s.value("address", "");
                sv.port = uint16_t(s.value("port", 19132));
                if (!sv.address.empty()) servers_.push_back(std::move(sv));
            }
        }
        return true;
    } catch (...) { return false; }
}

bool Resources::saveConfig(const std::string& path) const {
    nlohmann::json j = {
        {"username", settings_.username},
        {"renderDistance", settings_.renderDistance},
        {"fov", settings_.fov},
        {"sensitivity", settings_.sensitivity},
        {"guiScale", settings_.guiScale},
        {"servers", nlohmann::json::array()}
    };
    for (auto& s : servers_) j["servers"].push_back({{"name", s.name}, {"address", s.address}, {"port", s.port}});
    std::ofstream f(path);
    if (!f) return false;
    f << j.dump(2);
    return true;
}

} // namespace obsidian::ui
