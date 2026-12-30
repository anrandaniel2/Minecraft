#pragma once
// OreUI design tokens: the colour/spacing/radius vocabulary the client
// screens are styled with. These are values, not a renderer; widgets
// carry an OreUiStyle so the Vulkan UI pass (and headless tests) can
// resolve final colours without re-deriving theme rules.
#include <cstdint>

namespace obsidian {

struct Rgba {
    uint8_t r = 255, g = 255, b = 255, a = 255;
    constexpr bool operator==(const Rgba& o) const {
        return r == o.r && g == o.g && b == o.b && a == o.a;
    }
};
inline constexpr Rgba rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    return {r, g, b, a};
}

struct OreUiStyle {
    Rgba background{0, 0, 0, 0};
    Rgba foreground{255, 255, 255, 255};
    Rgba border{0, 0, 0, 0};
    Rgba accent{0x7F, 0xC7, 0x2E, 255}; // Minecraft green accent
    float corner_radius = 6.0f;
    float padding = 8.0f;
    float font_size = 14.0f;
};

struct OreUiTheme {
    // Dark menu palette in the OreUI family.
    OreUiStyle screen_background{rgba(20, 24, 33, 242), rgba(235, 240, 245), rgba(0, 0, 0, 0),
                                 rgba(127, 199, 46), 0.0f, 16.0f, 16.0f};
    OreUiStyle panel{rgba(38, 44, 57, 235), rgba(235, 240, 245), rgba(90, 100, 120, 160),
                     rgba(127, 199, 46), 8.0f, 12.0f, 14.0f};
    OreUiStyle button_normal{rgba(52, 60, 76, 255), rgba(240, 245, 250), rgba(16, 20, 28, 255),
                             rgba(127, 199, 46), 6.0f, 10.0f, 14.0f};
    OreUiStyle button_hover{rgba(66, 76, 96, 255), rgba(255, 255, 255), rgba(127, 199, 46, 255),
                            rgba(127, 199, 46), 6.0f, 10.0f, 14.0f};
    OreUiStyle button_pressed{rgba(40, 48, 62, 255), rgba(220, 228, 238), rgba(16, 20, 28, 255),
                              rgba(127, 199, 46), 6.0f, 10.0f, 14.0f};
    OreUiStyle hud_text{rgba(0, 0, 0, 0), rgba(245, 245, 245), rgba(0, 0, 0, 0),
                        rgba(127, 199, 46), 0.0f, 0.0f, 14.0f};
    float spacing_small = 4.0f;
    float spacing_medium = 8.0f;
    float spacing_large = 16.0f;
};

inline const OreUiTheme& oreui_default_theme() {
    static const OreUiTheme theme;
    return theme;
}

} // namespace obsidian
