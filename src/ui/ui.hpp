#pragma once
// Retained-mode widget tree with a JSON-UI-flavoured layout model:
// anchors (9-point), pixel/percent sizes, offsets, layers, panel,
// stack_panel and grid containers. Layout is solved headlessly into
// absolute rects; rendering consumes the solved tree. This is the same
// data model Bedrock JSON-UI uses, so pack screens load without a
// translation layer. Drawing itself is a backend concern (Vulkan UI
// pass / text atlas), kept behind declarations in render hooks.
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "../engine/core/math.hpp"
#include "oreui_tokens.hpp"

namespace obsidian {

struct Rect {
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    bool contains(float px, float py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};

enum class AnchorPoint : uint8_t { TopLeft, TopMiddle, TopRight, MiddleLeft, Center,
                                   MiddleRight, BottomLeft, BottomMiddle, BottomRight };

AnchorPoint parse_anchor(const std::string& text, AnchorPoint fallback = AnchorPoint::TopLeft);
std::string anchor_name(AnchorPoint anchor);

enum class SizeKind : uint8_t { Px, Percent, Fill, Auto };
struct SizeSpec {
    SizeKind kind = SizeKind::Auto;
    float value = 0.0f;
    static SizeSpec px(float v) { return {SizeKind::Px, v}; }
    static SizeSpec percent(float v) { return {SizeKind::Percent, v}; }
    static SizeSpec fill(float scale = 1.0f) { return {SizeKind::Fill, scale}; }
    static SizeSpec auto_() { return {}; }
};
// Parses "100%", "100px", "fill", plain numbers (px). Returns Auto on junk.
SizeSpec parse_size(const std::string& text);
SizeSpec parse_size_value(const class JsonValue& v);

enum class WidgetType : uint8_t { Panel, StackPanel, Grid, Label, Button, Image,
                                  ProgressBar, TextBox, Unknown };

struct Widget {
    std::string id;
    WidgetType type = WidgetType::Unknown;
    std::string type_name; // original JSON type string
    std::string text;
    std::string texture; // image/button texture path
    AnchorPoint anchor_from = AnchorPoint::TopLeft;
    AnchorPoint anchor_to = AnchorPoint::TopLeft;
    Vec2f offset{0.0f, 0.0f};
    SizeSpec size_w = SizeSpec::auto_();
    SizeSpec size_h = SizeSpec::auto_();
    float layer = 0.0f;
    float alpha = 1.0f;
    bool visible = true;
    bool enabled = true;
    bool clips_children = false;
    // Stack panel specifics.
    bool stack_horizontal = false;
    float stack_spacing = 0.0f;
    // Grid specifics.
    int grid_columns = 1;
    float grid_cell_w = 0.0f, grid_cell_h = 0.0f; // 0 = derive from children
    // Progress bar.
    float progress = 0.0f;
    // Style tokens applied by factories (OreUI / JSON-UI bindings).
    OreUiStyle style;
    bool styled = false;
    std::function<void()> on_click;

    std::vector<std::unique_ptr<Widget>> children;
    Rect rect{}; // solved by layout()
    Widget* parent = nullptr;

    Widget* add_child(std::unique_ptr<Widget> child) {
        child->parent = this;
        children.push_back(std::move(child));
        return children.back().get();
    }
    Widget* find_by_id(const std::string& wanted) {
        if (id == wanted) return this;
        for (auto& c : children)
            if (Widget* found = c->find_by_id(wanted)) return found;
        return nullptr;
    }
    int64_t effective_layer() const {
        int64_t total = static_cast<int64_t>(layer);
        for (const Widget* p = parent; p; p = p->parent)
            total += static_cast<int64_t>(p->layer);
        return total;
    }
};

// Solves layout for `root` inside `available` and writes absolute rects.
void layout_tree(Widget& root, Rect available);
// Draw-order traversal: parents before children, siblings by layer then
// insertion order. Invisible subtrees are skipped.
std::vector<Widget*> draw_order(Widget& root);
// Deepest enabled visible widget containing the point, or nullptr.
Widget* hit_test(Widget& root, float x, float y);
// Convenience factories used by screens/HUD.
std::unique_ptr<Widget> make_panel(const std::string& id);
std::unique_ptr<Widget> make_label(const std::string& id, const std::string& text);
std::unique_ptr<Widget> make_button(const std::string& id, const std::string& text,
                                    const OreUiStyle* style = nullptr);
std::unique_ptr<Widget> make_image(const std::string& id, const std::string& texture);

// A screen owns a widget root and handles input routing before the HUD.
// Returning true from a handler consumes the event.
class Screen {
public:
    explicit Screen(std::unique_ptr<Widget> root) : root_(std::move(root)) {}
    virtual ~Screen() = default;
    virtual void on_open() {}
    virtual void on_close() {}
    Widget& root() { return *root_; }
    const Widget& root() const { return *root_; }
    virtual bool handle_pointer(float x, float y, bool down) {
        Widget* hit = hit_test(*root_, x, y);
        if (hit && down && hit->type == WidgetType::Button && hit->on_click) {
            hit->on_click();
            return true;
        }
        return hit && down;
    }
    virtual bool handle_key(int key_code, bool down) {
        (void)key_code; (void)down;
        return false;
    }
    void layout(Rect available) { layout_tree(*root_, available); }

private:
    std::unique_ptr<Widget> root_;
};

class ScreenStack {
public:
    void push(std::unique_ptr<Screen> screen) {
        if (screen) screen->on_open();
        stack_.push_back(std::move(screen));
    }
    void pop() {
        if (!stack_.empty()) {
            stack_.back()->on_close();
            stack_.pop_back();
        }
    }
    Screen* top() { return stack_.empty() ? nullptr : stack_.back().get(); }
    size_t size() const { return stack_.size(); }
    bool empty() const { return stack_.empty(); }

private:
    std::vector<std::unique_ptr<Screen>> stack_;
};

} // namespace obsidian
