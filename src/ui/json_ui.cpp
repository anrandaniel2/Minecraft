#include "json_ui.hpp"

#include <algorithm>

namespace obsidian {
namespace {

std::string substitute_variables(const std::string& text,
                                 const std::unordered_map<std::string, std::string>& vars) {
    if (text.empty() || text[0] != '$') return text;
    auto it = vars.find(text);
    if (it != vars.end()) return it->second;
    return text;
}

WidgetType widget_type_for(const std::string& name) {
    if (name == "panel") return WidgetType::Panel;
    if (name == "stack_panel") return WidgetType::StackPanel;
    if (name == "grid") return WidgetType::Grid;
    if (name == "label") return WidgetType::Label;
    if (name == "button") return WidgetType::Button;
    if (name == "image") return WidgetType::Image;
    if (name == "progress_bar") return WidgetType::ProgressBar;
    if (name == "text_edit_box" || name == "text_box") return WidgetType::TextBox;
    return WidgetType::Unknown;
}

class Builder {
public:
    Builder(const JsonValue& document, const JsonUiOptions& options)
        : doc_(document), options_(options) {
        for (const auto& [name, value] : doc_.as_object()) {
            if (!value.is_object()) continue;
            definitions_[name] = &value;
            auto at = name.find('@');
            if (at != std::string::npos) base_definitions_[name.substr(0, at)] = &value;
        }
    }

    std::unique_ptr<Widget> build_root() {
        if (!options_.root_control.empty()) {
            auto def = find_definition(options_.root_control);
            if (def) return build_named(options_.root_control, def);
            return nullptr;
        }
        // Prefer a control literally named "main", else the first
        // panel/stack/grid in declaration order.
        if (auto def = find_definition("main")) return build_named("main", def);
        for (const auto& [name, value] : doc_.as_object()) {
            if (!value.is_object()) continue;
            const JsonValue* type = value.find("type");
            if (!type) continue;
            WidgetType t = widget_type_for(type->as_string());
            if (t == WidgetType::Panel || t == WidgetType::StackPanel || t == WidgetType::Grid)
                return build_named(name, &value);
        }
        for (const auto& [name, value] : doc_.as_object()) {
            if (value.is_object()) return build_named(name, &value);
        }
        return make_panel("root");
    }

private:
    const JsonValue* find_definition(const std::string& name) const {
        auto it = definitions_.find(name);
        if (it != definitions_.end()) return it->second;
        auto at = name.find('@');
        std::string base = at == std::string::npos ? name : name.substr(0, at);
        auto bit = base_definitions_.find(base);
        return bit == base_definitions_.end() ? nullptr : bit->second;
    }

    std::string field_string(const JsonValue& obj, const char* key) const {
        const JsonValue* v = obj.find(key);
        if (!v) return {};
        if (v->is_string()) return substitute_variables(v->as_string(), options_.variables);
        return {};
    }

    void apply_fields(Widget& widget, const JsonValue& obj) {
        std::string type = field_string(obj, "type");
        widget.type_name = type.empty() ? widget.type_name : type;
        widget.type = widget_type_for(widget.type_name);
        if (widget.type == WidgetType::Unknown && !widget.type_name.empty())
            widget.type = WidgetType::Panel; // layout-capable fallback

        widget.text = field_string(obj, "text");
        widget.texture = field_string(obj, "texture");
        if (widget.texture.empty()) widget.texture = field_string(obj, "src");
        widget.anchor_from = parse_anchor(field_string(obj, "anchor_from"), widget.anchor_from);
        widget.anchor_to = parse_anchor(field_string(obj, "anchor_to"), widget.anchor_to);

        if (const JsonValue* offset = obj.find("offset")) {
            if (offset->is_array() && offset->as_array().size() >= 2) {
                widget.offset.x = static_cast<float>(offset->as_array()[0].as_number());
                widget.offset.y = static_cast<float>(offset->as_array()[1].as_number());
            }
        }
        if (const JsonValue* size = obj.find("size")) {
            if (size->is_array() && size->as_array().size() >= 2) {
                widget.size_w = parse_size_value(size->as_array()[0]);
                widget.size_h = parse_size_value(size->as_array()[1]);
            }
        }
        if (const JsonValue* layer = obj.find("layer"))
            widget.layer = static_cast<float>(layer->as_number());
        if (const JsonValue* alpha = obj.find("alpha"))
            widget.alpha = static_cast<float>(alpha->as_number());
        if (const JsonValue* visible = obj.find("visible"))
            widget.visible = visible->as_bool(true);
        if (widget.type == WidgetType::StackPanel) {
            std::string orientation = field_string(obj, "orientation");
            widget.stack_horizontal = orientation == "horizontal";
            if (const JsonValue* spacing = obj.find("spacing"))
                widget.stack_spacing = static_cast<float>(spacing->as_number());
        }
        if (widget.type == WidgetType::Grid) {
            if (const JsonValue* cols = obj.find("grid_dimensions"))
                widget.grid_columns = static_cast<int>(cols->as_int(1));
            if (const JsonValue* cw = obj.find("grid_item_width"))
                widget.grid_cell_w = static_cast<float>(cw->as_number());
            if (const JsonValue* ch = obj.find("grid_item_height"))
                widget.grid_cell_h = static_cast<float>(ch->as_number());
        }
        if (widget.type == WidgetType::ProgressBar) {
            if (const JsonValue* value = obj.find("value"))
                widget.progress = static_cast<float>(value->as_number());
        }
    }

    void add_children(Widget& widget, const JsonValue& obj) {
        const JsonValue* controls = obj.find("controls");
        if (controls && !controls->is_array()) controls = nullptr;
        if (!controls) controls = obj.find("children");
        if (!controls || !controls->is_array()) return;
        for (const JsonValue& entry : controls->as_array()) {
            if (!entry.is_object()) continue;
            // A control entry is either {"name": {...definition...}} (a
            // single-key wrapper) or a definition object itself.
            if (entry.as_object().size() == 1) {
                const auto& [child_name, child_def] = entry.as_object().front();
                if (child_def.is_object()) {
                    widget.add_child(build_named(child_name, &child_def));
                    continue;
                }
            }
            widget.add_child(build_object("", &entry, 0));
        }
    }

    std::unique_ptr<Widget> build_named(const std::string& name, const JsonValue* definition) {
        return build_object(name, definition, 0);
    }

    std::unique_ptr<Widget> build_object(const std::string& name, const JsonValue* definition,
                                         int depth) {
        auto widget = std::make_unique<Widget>();
        widget->id = name;
        if (!definition || depth > 32) {
            widget->type = WidgetType::Panel;
            widget->type_name = "panel";
            return widget;
        }
        // Inheritance: "parent@namespace" merges base fields under own.
        std::string self_type = field_string(*definition, "type");
        if (self_type.empty()) {
            if (const JsonValue* parent_ref = definition->find("parent")) {
                (void)parent_ref;
            }
        }
        // Explicit inheritance via a definition whose "type" looks like
        // "name@namespace" (common JSON-UI pattern: "type": "panel@x").
        const JsonValue* base = nullptr;
        size_t at = self_type.find('@');
        if (at != std::string::npos) {
            base = find_definition(self_type);
            std::string stripped = self_type.substr(0, at);
            widget->type_name = stripped;
        }
        if (base && base != definition) apply_fields(*widget, *base);
        apply_fields(*widget, *definition);
        if (widget->type_name.empty()) {
            widget->type_name = "panel";
            widget->type = WidgetType::Panel;
        }
        add_children(*widget, *definition);
        return widget;
    }

    const JsonValue& doc_;
    const JsonUiOptions& options_;
    std::unordered_map<std::string, const JsonValue*> definitions_;
    std::unordered_map<std::string, const JsonValue*> base_definitions_;
};

} // namespace

std::optional<std::unique_ptr<Widget>> JsonUiLoader::load(const std::string& text,
                                                          const JsonUiOptions& options,
                                                          std::string* error) {
    auto parsed = parse_json(text, error);
    if (!parsed || !parsed->is_object()) {
        if (error && error->empty()) *error = "JSON-UI document must be an object";
        return std::nullopt;
    }
    Builder builder(*parsed, options);
    auto root = builder.build_root();
    if (!root) {
        if (error) *error = "no root control found";
        return std::nullopt;
    }
    return root;
}

} // namespace obsidian
