#include "ui.hpp"

#include "../engine/core/json.hpp"

#include <algorithm>
#include <cctype>

namespace obsidian {

AnchorPoint parse_anchor(const std::string& text, AnchorPoint fallback) {
    if (text == "top_left") return AnchorPoint::TopLeft;
    if (text == "top_middle") return AnchorPoint::TopMiddle;
    if (text == "top_right") return AnchorPoint::TopRight;
    if (text == "middle_left") return AnchorPoint::MiddleLeft;
    if (text == "center") return AnchorPoint::Center;
    if (text == "middle_right") return AnchorPoint::MiddleRight;
    if (text == "bottom_left") return AnchorPoint::BottomLeft;
    if (text == "bottom_middle") return AnchorPoint::BottomMiddle;
    if (text == "bottom_right") return AnchorPoint::BottomRight;
    return fallback;
}

std::string anchor_name(AnchorPoint anchor) {
    switch (anchor) {
        case AnchorPoint::TopLeft: return "top_left";
        case AnchorPoint::TopMiddle: return "top_middle";
        case AnchorPoint::TopRight: return "top_right";
        case AnchorPoint::MiddleLeft: return "middle_left";
        case AnchorPoint::Center: return "center";
        case AnchorPoint::MiddleRight: return "middle_right";
        case AnchorPoint::BottomLeft: return "bottom_left";
        case AnchorPoint::BottomMiddle: return "bottom_middle";
        case AnchorPoint::BottomRight: return "bottom_right";
    }
    return "top_left";
}

namespace {
void anchor_point(AnchorPoint anchor, float w, float h, float& ax, float& ay) {
    ax = 0.0f; ay = 0.0f;
    switch (anchor) {
        case AnchorPoint::TopLeft: ax = 0; ay = 0; break;
        case AnchorPoint::TopMiddle: ax = w * 0.5f; ay = 0; break;
        case AnchorPoint::TopRight: ax = w; ay = 0; break;
        case AnchorPoint::MiddleLeft: ax = 0; ay = h * 0.5f; break;
        case AnchorPoint::Center: ax = w * 0.5f; ay = h * 0.5f; break;
        case AnchorPoint::MiddleRight: ax = w; ay = h * 0.5f; break;
        case AnchorPoint::BottomLeft: ax = 0; ay = h; break;
        case AnchorPoint::BottomMiddle: ax = w * 0.5f; ay = h; break;
        case AnchorPoint::BottomRight: ax = w; ay = h; break;
    }
}
float resolve_size(SizeSpec spec, float parent_extent, float auto_value) {
    switch (spec.kind) {
        case SizeKind::Px: return spec.value;
        case SizeKind::Percent: return parent_extent * spec.value / 100.0f;
        case SizeKind::Fill: return parent_extent * spec.value;
        case SizeKind::Auto: return auto_value;
    }
    return auto_value;
}

void layout_widget(Widget& widget, Rect parent_rect);

void layout_stack_children(Widget& widget, Rect& cursor_rect) {
    // Stack layout overrides anchor placement along the stack axis.
    float main_cursor = widget.stack_horizontal ? cursor_rect.x : cursor_rect.y;
    for (auto& child_ptr : widget.children) {
        Widget& child = *child_ptr;
        if (!child.visible) continue;
        float child_main = widget.stack_horizontal
                               ? resolve_size(child.size_w, cursor_rect.w, 0.0f)
                               : resolve_size(child.size_h, cursor_rect.h, 0.0f);
        float child_cross = widget.stack_horizontal
                                ? resolve_size(child.size_h, cursor_rect.h,
                                               child.size_h.kind == SizeKind::Auto
                                                   ? cursor_rect.h
                                                   : 0.0f)
                                : resolve_size(child.size_w, cursor_rect.w,
                                               child.size_w.kind == SizeKind::Auto
                                                   ? cursor_rect.w
                                                   : 0.0f);
        Rect allocated;
        if (widget.stack_horizontal) {
            allocated = {main_cursor, cursor_rect.y, child_main, child_cross};
            child.rect = allocated;
            main_cursor += child_main + widget.stack_spacing;
        } else {
            allocated = {cursor_rect.x, main_cursor, child_cross, child_main};
            child.rect = allocated;
            main_cursor += child_main + widget.stack_spacing;
        }
        layout_widget(child, allocated);
    }
}

void layout_grid_children(Widget& widget, Rect content) {
    int cols = std::max(1, widget.grid_columns);
    float cell_w = widget.grid_cell_w > 0.0f
                       ? widget.grid_cell_w
                       : (content.w / static_cast<float>(cols));
    float cell_h = widget.grid_cell_h > 0.0f ? widget.grid_cell_h : cell_w;
    size_t index = 0;
    for (auto& child_ptr : widget.children) {
        Widget& child = *child_ptr;
        if (!child.visible) continue;
        int col = static_cast<int>(index % static_cast<size_t>(cols));
        int row = static_cast<int>(index / static_cast<size_t>(cols));
        Rect cell{content.x + static_cast<float>(col) * cell_w,
                  content.y + static_cast<float>(row) * cell_h, cell_w, cell_h};
        float w = resolve_size(child.size_w, cell.w, cell.w);
        float h = resolve_size(child.size_h, cell.h, cell.h);
        child.rect = {cell.x, cell.y, w, h};
        layout_widget(child, child.rect);
        ++index;
    }
}

void layout_widget(Widget& widget, Rect parent_rect) {
    Rect content = widget.rect;
    if (content.w == 0.0f && content.h == 0.0f) content = parent_rect;
    if (widget.type == WidgetType::StackPanel) {
        layout_stack_children(widget, content);
        return;
    }
    if (widget.type == WidgetType::Grid) {
        layout_grid_children(widget, content);
        return;
    }
    for (auto& child_ptr : widget.children) {
        Widget& child = *child_ptr;
        if (!child.visible) {
            child.rect = {0, 0, 0, 0};
            continue;
        }
        float from_ax, from_ay, to_ax, to_ay;
        anchor_point(child.anchor_from, content.w, content.h, from_ax, from_ay);
        float w = resolve_size(child.size_w, content.w, 0.0f);
        float h = resolve_size(child.size_h, content.h, 0.0f);
        anchor_point(child.anchor_to, w, h, to_ax, to_ay);
        float x = content.x + from_ax - to_ax + child.offset.x;
        float y = content.y + from_ay - to_ay + child.offset.y;
        child.rect = {x, y, w, h};
        layout_widget(child, child.rect);
    }
}

} // namespace

void layout_tree(Widget& root, Rect available) {
    root.rect = available;
    layout_widget(root, available);
}

std::vector<Widget*> draw_order(Widget& root) {
    std::vector<Widget*> out;
    std::function<void(Widget*)> visit = [&](Widget* w) {
        if (!w->visible) return;
        out.push_back(w);
        std::vector<Widget*> kids;
        for (auto& c : w->children) kids.push_back(c.get());
        std::stable_sort(kids.begin(), kids.end(), [](const Widget* a, const Widget* b) {
            return a->effective_layer() < b->effective_layer();
        });
        for (Widget* k : kids) visit(k);
    };
    visit(&root);
    return out;
}

Widget* hit_test(Widget& root, float x, float y) {
    Widget* best = nullptr;
    // Reverse draw order approximates topmost-first picking.
    auto order = draw_order(root);
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        Widget* w = *it;
        if (!w->enabled || !w->visible) continue;
        if (w->rect.w > 0.0f && w->rect.h > 0.0f && w->rect.contains(x, y)) {
            best = w;
            break;
        }
    }
    return best;
}

std::unique_ptr<Widget> make_panel(const std::string& id) {
    auto w = std::make_unique<Widget>();
    w->id = id;
    w->type = WidgetType::Panel;
    w->type_name = "panel";
    return w;
}
std::unique_ptr<Widget> make_label(const std::string& id, const std::string& text) {
    auto w = std::make_unique<Widget>();
    w->id = id;
    w->type = WidgetType::Label;
    w->type_name = "label";
    w->text = text;
    w->style = oreui_default_theme().hud_text;
    w->styled = true;
    return w;
}
std::unique_ptr<Widget> make_button(const std::string& id, const std::string& text,
                                    const OreUiStyle* style) {
    auto w = std::make_unique<Widget>();
    w->id = id;
    w->type = WidgetType::Button;
    w->type_name = "button";
    w->text = text;
    w->style = style ? *style : oreui_default_theme().button_normal;
    w->styled = true;
    return w;
}
std::unique_ptr<Widget> make_image(const std::string& id, const std::string& texture) {
    auto w = std::make_unique<Widget>();
    w->id = id;
    w->type = WidgetType::Image;
    w->type_name = "image";
    w->texture = texture;
    return w;
}

SizeSpec parse_size(const std::string& text) {
    if (text.empty()) return SizeSpec::auto_();
    if (text == "fill") return SizeSpec::fill(1.0f);
    if (text == "auto") return SizeSpec::auto_();
    // Trim whitespace.
    size_t begin = 0;
    while (begin < text.size() && std::isspace(static_cast<unsigned char>(text[begin]))) ++begin;
    size_t end = text.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
    std::string t = text.substr(begin, end - begin);
    bool percent = !t.empty() && t.back() == '%';
    if (percent) t.pop_back();
    if (t.size() > 2 && t.substr(t.size() - 2) == "px") t = t.substr(0, t.size() - 2);
    try {
        float value = std::stof(t);
        return percent ? SizeSpec::percent(value) : SizeSpec::px(value);
    } catch (...) {
        return SizeSpec::auto_();
    }
}

SizeSpec parse_size_value(const JsonValue& v) {
    if (v.is_number()) return SizeSpec::px(static_cast<float>(v.as_number()));
    if (v.is_string()) return parse_size(v.as_string());
    if (v.is_array() && v.as_array().size() == 2) {
        // JSON-UI two-value form [px, percent] / [percent, px] etc.
        const auto& arr = v.as_array();
        if (arr[0].is_number() && arr[1].is_number()) {
            double a = arr[0].as_number(), b = arr[1].as_number();
            if (a != 0.0 && b == 0.0) return SizeSpec::px(static_cast<float>(a));
            if (b != 0.0 && a == 0.0) return SizeSpec::percent(static_cast<float>(b));
            return SizeSpec::px(static_cast<float>(a));
        }
        return parse_size_value(arr[0]);
    }
    return SizeSpec::auto_();
}

} // namespace obsidian
