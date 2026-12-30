// =============================================================================
// OBSIDIAN - JSON-UI element system
// -----------------------------------------------------------------------------
// Declarative UI model mirroring Minecraft's JSON-UI: a tree of elements
// (panel / text / image / button) loaded from JSON definitions. Each element
// carries layout properties (position, size, scale, rotation, color,
// alignment, ...) plus content (text, texture). The renderer-agnostic scene
// tree supports hit-testing, element lookup by name, and action handling.
// =============================================================================
#pragma once

#include "ui/json/json_value.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace obsidian::ui::jsonui {

enum class ElementType : uint8_t { Panel, Text, Image, Button };

// RGBA color, components 0..1.
struct Color {
    float r = 0, g = 0, b = 0, a = 1;

    static Color from_u32(uint32_t hex) { // 0xRRGGBBAA
        return Color{(float)((hex >> 24) & 0xFF) / 255.f, (float)((hex >> 16) & 0xFF) / 255.f,
                     (float)((hex >> 8) & 0xFF) / 255.f, (float)(hex & 0xFF) / 255.f};
    }
    uint32_t to_u32() const {
        return ((uint32_t)(r * 255) << 24) | ((uint32_t)(g * 255) << 16) |
               ((uint32_t)(b * 255) << 8) | (uint32_t)(a * 255);
    }
};

struct Layout {
    float x = 0, y = 0;             // absolute position in pixels
    float w = 0, h = 0;             // size in pixels (0 = auto/parent-fill)
    float scale = 1.f;              // UI scale factor
    float rotation = 0.f;           // degrees
    Color color = Color{1, 1, 1, 1};
    float alpha = 1.f;
    bool visible = true;
};

struct TextContent {
    std::string text;
    float size = 0.f;               // 0 = default (14px * scale)
    Color color = Color{1, 1, 1, 1};
    bool italic = false;
    bool bold = false;
    bool shadow = false;
    int align = 0;                  // 0 left, 1 center, 2 right
};

struct ImageContent {
    std::string texture;            // atlas/texture path
    float u0 = 0, v0 = 0, u1 = 1, v1 = 1; // texture region
};

class Element {
public:
    ElementType type = ElementType::Panel;
    std::string name;                // programmatic handle for lookup
    Layout layout;
    TextContent text;
    ImageContent image;
    std::string action;              // JSON-UI action (e.g. "open_screen")
    std::string onClickAction;       // button action
    std::vector<Element> children;   // stable once a screen is loaded

    // Is point (px, py) inside this element's rect?
    bool hit_test(float px, float py) const {
        return layout.visible && px >= layout.x && px < layout.x + layout.w &&
               py >= layout.y && py < layout.y + layout.h;
    }
};

// A complete JSON-UI screen: a root panel with children.
class JsonScreen {
public:
    // Parse a screen definition: { "type": "panel", "name": ..., "elements": [...] }
    // Returns false on invalid structure.
    bool load(const json::Value& def);
    bool load_text(const std::string& text) {
        json::Value v;
        return json::Value::parse(text, v) && load(v);
    }

    Element& root() { return root_; }
    const Element& root() const { return root_; }
    Element* find(const std::string& name);           // recursive lookup
    const Element* find(const std::string& name) const;

    // Hit-test the whole screen; returns the topmost element under the point.
    const Element* hit(float px, float py) const;

    bool valid() const { return valid_; }

private:
    Element root_;
    bool valid_ = false;
    bool parse_element(const json::Value& def, Element& out);
    Element* find_in(Element& parent, const std::string& name);
    const Element* hit_in(const Element& parent, float px, float py) const;
};

} // namespace obsidian::ui::jsonui
