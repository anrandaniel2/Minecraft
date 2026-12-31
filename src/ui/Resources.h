#pragma once
#include <cstdint>
#include <string>
#include <vector>

#if defined(__ANDROID__)
#include <android/asset_manager.h>
#endif

namespace obsidian::ui {

struct UiVertex {
    float x, y, u, v;
    uint8_t r, g, b, a;
};
static_assert(sizeof(UiVertex) == 20);

struct UiFrame {
    std::vector<UiVertex> vertices;
    void clear() { vertices.clear(); }
    size_t quadCount() const { return vertices.size() / 6; }
};

struct Settings {
    std::string username = "Obsidian";
    int renderDistance = 12;
    float fov = 70.0f;
    float sensitivity = 0.5f;
    float guiScale = 1.0f;
    bool vsync = true;
    bool touchControls = false;
    bool showDebug = false;
};

struct SavedServer {
    std::string name;
    std::string address;
    uint16_t port = 19132;
};

class Resources {
public:
    bool loadFont(const std::vector<uint8_t>& ttf);
    bool loadDefaultFont(const std::string& path);
    // Bakes UI atlas (font glyphs + widget sprites) into RGBA pixels.
    bool buildAtlas();
    const std::vector<uint8_t>& atlasPixels() const { return atlas_; }
    uint32_t atlasWidth() const { return 512; }
    uint32_t atlasHeight() const { return 512; }

    struct Glyph {
        float u0, v0, u1, v1;
        float advance;
        int x0, y0, x1, y1;
    };
    const Glyph* glyph(char c) const;
    float lineHeight() const { return 32.0f; }
    float measureText(const std::string& text, float scale = 1.0f) const;

    // Widget sprite UVs (in the lower half of atlas).
    struct Rect { float u0, v0, u1, v1; };
    Rect widget(int id) const;
    static constexpr int kButton = 0, kButtonHover = 1, kPanel = 2, kSlot = 3,
                         kSlotSelected = 4, kHeart = 5, kHeartEmpty = 6,
                         kFood = 7, kFoodEmpty = 8, kHotbar = 9, kCrosshair = 10,
                         kWhite = 11, kToggleOn = 12, kToggleOff = 13;

    Settings& settings() { return settings_; }
    const Settings& settings() const { return settings_; }
    std::vector<SavedServer>& servers() { return servers_; }
    const std::vector<SavedServer>& servers() const { return servers_; }
    bool loadConfig(const std::string& path);
    bool saveConfig(const std::string& path) const;

#if defined(__ANDROID__)
    // Set the APK asset manager so assets/ can be read from inside the APK
    // (std::ifstream cannot read assets stored in the APK zip on Android).
    static void setAssetManager(AAssetManager* mgr);
    static AAssetManager* assetManager() { return assetManager_; }
#endif

private:
#if defined(__ANDROID__)
    static AAssetManager* assetManager_;
#endif
    std::vector<uint8_t> fontData_;
    std::vector<uint8_t> atlas_;
    Glyph glyphs_[128]{};
    bool hasGlyphs_[128]{};
    Settings settings_;
    std::vector<SavedServer> servers_;
};

} // namespace obsidian::ui
