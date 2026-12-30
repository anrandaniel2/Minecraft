// OBSIDIAN - JSON-UI element system implementation.
#include "ui/jsonui/json_ui.h"

namespace obsidian::ui::jsonui {

using obsidian::ui::json::Value;

static ElementType element_type_from_string(const std::string& s) {
    if (s == "text") return ElementType::Text;
    if (s == "image") return ElementType::Image;
    if (s == "button") return ElementType::Button;
    return ElementType::Panel;
}

bool JsonScreen::load(const json::Value& def) {
    root_ = Element{};
    valid_ = false;
    if (!def.is_object()) return false;
    // A screen def is either a bare panel element or { elements: [...] }.
    if (def.has("elements")) {
        root_.type = ElementType::Panel;
        root_.name = def.get_string("name", "root");
        // Screen-level layout from the wrapper object.
        root_.layout.x = (float)def.get_number("x", 0);
        root_.layout.y = (float)def.get_number("y", 0);
        root_.layout.w = (float)def.get_number("w", def.get_number("width", 0));
        root_.layout.h = (float)def.get_number("h", def.get_number("height", 0));
        for (const auto& child : def.at("elements").as_array()) {
            Element childEl;
            if (!parse_element(child, childEl)) return false;
            childEl.layout.x += root_.layout.x;
            childEl.layout.y += root_.layout.y;
            childEl.layout.w = childEl.layout.w > 0 ? childEl.layout.w
                                                    : root_.layout.w - childEl.layout.x;
            childEl.layout.h = childEl.layout.h > 0 ? childEl.layout.h
                                                    : root_.layout.h - childEl.layout.y;
            root_.children.push_back(std::move(childEl));
        }
    } else {
        // Bare element definition: parse it as the root itself.
        if (!parse_element(def, root_)) return false;
    }
    valid_ = true;
    return true;
}

bool JsonScreen::parse_element(const json::Value& def, Element& out) {
    if (!def.is_object()) return false;
    out = Element{};
    const std::string& type = def.get_string("type", "panel");
    out.type = element_type_from_string(type);
    out.name = def.get_string("name", "");
    out.action = def.get_string("action", "");
    out.onClickAction = def.get_string("on_click", def.get_string("onClick", ""));

    out.layout.x = (float)def.get_number("x", 0);
    out.layout.y = (float)def.get_number("y", 0);
    out.layout.w = (float)def.get_number("w", def.get_number("width", 0));
    out.layout.h = (float)def.get_number("h", def.get_number("height", 0));
    out.layout.scale = (float)def.get_number("scale", 1);
    out.layout.rotation = (float)def.get_number("rotation", 0);
    out.layout.visible = def.get_bool("visible", true);

    if (const Value* color = def.get("color")) {
        if (color->is_number()) {
            out.layout.color = Color::from_u32((uint32_t)color->as_number());
        } else if (color->is_object()) {
            out.layout.color = Color{
                (float)color->get_number("r", 1), (float)color->get_number("g", 1),
                (float)color->get_number("b", 1), (float)color->get_number("a", 1)};
        }
    }

    if (const Value* text = def.get("text")) {
        out.text.text = text->as_string();
    }
    out.text.size = (float)def.get_number("size", 0);
    if (const Value* textColor = def.get("text_color")) {
        if (textColor->is_number())
            out.text.color = Color::from_u32((uint32_t)textColor->as_number());
    }
    out.text.italic = def.get_bool("italic", false);
    out.text.bold = def.get_bool("bold", false);
    out.text.shadow = def.get_bool("shadow", false);
    const std::string& align = def.get_string("align", "left");
    if (align == "center") out.text.align = 1;
    else if (align == "right") out.text.align = 2;

    out.image.texture = def.get_string("texture", "");
    out.image.u0 = (float)def.get_number("u", 0);
    out.image.v0 = (float)def.get_number("v", 0);
    out.image.u1 = (float)def.get_number("u2", out.image.u0 + 1);
    out.image.v1 = (float)def.get_number("v2", out.image.v0 + 1);

    // Nested children (panels can contain elements).
    if (def.has("elements")) {
        for (const auto& child : def.at("elements").as_array()) {
            Element childEl;
            if (!parse_element(child, childEl)) return false;
            childEl.layout.x += out.layout.x;
            childEl.layout.y += out.layout.y;
            out.children.push_back(std::move(childEl));
        }
    }
    return true;
}

Element* JsonScreen::find(const std::string& name) {
    if (root_.name == name) return &root_;
    for (Element& c : root_.children) {
        if (c.name == name) return &c;
        if (Element* deep = find_in(c, name)) return deep;
    }
    return nullptr;
}

Element* JsonScreen::find_in(Element& parent, const std::string& name) {
    if (parent.name == name) return &parent;
    for (Element& c : parent.children) {
        if (c.name == name) return &c;
        if (Element* deep = find_in(c, name)) return deep;
    }
    return nullptr;
}

const Element* JsonScreen::find(const std::string& name) const {
    return const_cast<JsonScreen*>(this)->find(name);
}

const Element* JsonScreen::hit(float px, float py) const {
    // Later siblings are drawn on top: iterate in reverse, topmost first.
    for (auto it = root_.children.rbegin(); it != root_.children.rend(); ++it) {
        const Element& c = *it;
        if (c.layout.visible && c.hit_test(px, py)) {
            const Element* nested = hit_in(c, px, py);
            return nested ? nested : &c;
        }
    }
    if (root_.hit_test(px, py)) return &root_;
    return nullptr;
}

const Element* JsonScreen::hit_in(const Element& parent, float px, float py) const {
    for (auto it = parent.children.rbegin(); it != parent.children.rend(); ++it) {
        const Element& c = *it;
        if (c.layout.visible && c.hit_test(px, py)) {
            const Element* nested = hit_in(c, px, py);
            return nested ? nested : &c;
        }
    }
    if (parent.hit_test(px, py)) return &parent;
    return nullptr;
}

} // namespace obsidian::ui::jsonui
