#include "ui/widgets.h"

#include "engine/input.h"
#include "renderer/font.h"

#include <algorithm>
#include <cmath>

namespace obsidian::ui {

UiCanvas::UiCanvas(RenderFrame& frame, const InputState& input, float scale)
    : frame_(frame), input_(input), scale_(scale) {}

bool UiCanvas::hovered(const Rect& bounds) const {
    if (bounds.contains(input_.mouse_x(), input_.mouse_y())) return true;
    for (const auto& point : input_.touches()) if (point.active && bounds.contains(point.x, point.y)) return true;
    return false;
}

bool UiCanvas::pressed(const Rect& bounds) const {
    if (hovered(bounds) && (input_.mouse_down(0) || input_.mouse_pressed(0))) return true;
    for (const auto& point : input_.touches())
        if (input_.touch_pressed(point.id) && bounds.contains(point.x, point.y)) return true;
    return false;
}

void UiCanvas::hit(const Rect& bounds, UiAction action, const std::string& id, HitKind kind,
                   float minimum, float maximum, int value) {
    hits_.push_back({bounds, action, id, kind, minimum, maximum, value});
}

void UiCanvas::text(const std::string& value, const Rect& bounds, Color color, float scale, bool centered) {
    DrawCommand command;
    command.kind = DrawKind::Text;
    command.bounds = bounds;
    command.color = color;
    command.text = value;
    command.text_scale = scale * scale_ * 2.0f;
    command.centered = centered;
    frame_.ui.push_back(std::move(command));
}

void UiCanvas::panel(const Rect& bounds, Color fill, Color border) {
    DrawCommand command;
    command.kind = DrawKind::Rectangle;
    command.bounds = bounds;
    command.color = fill;
    command.secondary = border;
    command.thickness = std::max(1.0f, scale_);
    frame_.ui.push_back(std::move(command));
}

void UiCanvas::button(const Rect& bounds, const std::string& label, UiAction action,
                      const std::string& id, bool primary, bool enabled) {
    const auto hot = enabled && hovered(bounds);
    const auto down = enabled && pressed(bounds);
    auto fill = primary ? kAccent : (hot ? kPanelLight : kNeutral);
    if (down) fill = mix(fill, kBackground, 0.25f);
    if (!enabled) fill = mix(fill, kBackground, 0.65f);
    const auto shadow = Rect{bounds.x, bounds.y + std::max(1.0f, 2.0f * scale_), bounds.width, bounds.height};
    panel(shadow, mix(fill, kBackground, 0.55f), mix(fill, kBackground, 0.55f));
    panel(bounds, fill, hot ? kTextDim : fill);
    text(label, bounds, enabled ? kText : kTextDim, 1.0f, true);
    if (enabled) hit(bounds, action, id.empty() ? label : id);
}

void UiCanvas::tab(const Rect& bounds, const std::string& label, UiAction action,
                   const std::string& id, bool selected) {
    const auto hot = hovered(bounds);
    panel(bounds, selected ? kAccent : (hot ? kPanelLight : kPanel), selected ? kAccent : kEdge);
    text(label, bounds, selected ? kBackground : kText, 1.0f, true);
    hit(bounds, action, id);
}

void UiCanvas::slider(const Rect& bounds, const std::string& label, const std::string& value,
                      const std::string& id, float minimum, float maximum, int current) {
    text(label, {bounds.x, bounds.y, bounds.width * 0.65f, bounds.height}, kText);
    text(value, {bounds.x + bounds.width * 0.65f, bounds.y, bounds.width * 0.35f, bounds.height}, kTextDim, 1.0f, true);
    const auto track = Rect{bounds.x, bounds.bottom() - r(0.45f), bounds.width, r(0.45f)};
    panel(track, kNeutral, kNeutral);
    const auto amount = maximum == minimum ? 0.0f : (current - minimum) / (maximum - minimum);
    panel({track.x, track.y, track.width * amount, track.height}, kAccent, kAccent);
    const auto knob = Rect{track.x + track.width * amount - r(0.35f), track.y - r(0.25f), r(0.7f), r(0.95f)};
    panel(knob, kText, kBackground);
    hit({bounds.x, bounds.y, bounds.width, bounds.height}, UiAction::None, id,
        HitKind::Slider, minimum, maximum, current);
}

void UiCanvas::toggle(const Rect& bounds, const std::string& label, const std::string& id, bool value) {
    text(label, {bounds.x, bounds.y, bounds.width * 0.7f, bounds.height}, kText);
    const auto button_bounds = Rect{bounds.right() - r(4.0f), bounds.y, r(4.0f), bounds.height};
    button(button_bounds, value ? "On" : "Off", UiAction::None, id, value);
}

void UiCanvas::field(const Rect& bounds, const std::string& label, const std::string& value,
                     const std::string& id) {
    text(label, {bounds.x, bounds.y - r(1.5f), bounds.width, r(1.2f)}, kTextDim);
    panel(bounds, kBackground, kEdge);
    text(value.empty() ? "Tap to enter text" : value,
         {bounds.x + r(0.6f), bounds.y, bounds.width - r(1.2f), bounds.height}, kText);
    hit(bounds, UiAction::None, id, HitKind::TextField);
}

void UiCanvas::slot(const Rect& bounds, const std::string& label, const std::string& id,
                    UiAction action, bool selected, int count) {
    panel(bounds, selected ? kAccentDark : kPanelLight, selected ? kAccent : kEdge);
    if (!label.empty()) {
        const auto size = std::min(bounds.width, bounds.height) * 0.55f;
        panel({bounds.x + (bounds.width - size) * 0.5f, bounds.y + (bounds.height - size) * 0.5f,
               size, size}, kNeutral, kEdge);
        text(label, {bounds.x, bounds.y + bounds.height * 0.25f, bounds.width, bounds.height * 0.5f},
             kText, 0.8f, true);
    }
    if (count > 0) text(std::to_string(count), {bounds.right() - r(2.0f), bounds.bottom() - r(1.4f),
                                               r(1.8f), r(1.2f)}, kText, 0.8f, true);
    hit(bounds, action, id, HitKind::Slot);
}

void UiCanvas::separator(const Rect& bounds) { panel(bounds, kEdge, kEdge); }

void UiCanvas::line(const Rect& bounds, Color color, float thickness) {
    DrawCommand command;
    command.kind = DrawKind::Line;
    command.bounds = bounds;
    command.color = color;
    command.thickness = thickness;
    frame_.ui.push_back(std::move(command));
}

void UiCanvas::circle(const Rect& bounds, Color color, Color border) {
    DrawCommand command;
    command.kind = DrawKind::Circle;
    command.bounds = bounds;
    command.color = color;
    command.secondary = border;
    frame_.ui.push_back(std::move(command));
}

void UiCanvas::icon(const Rect& bounds, const std::string& kind, Color color) {
    const auto c = bounds.x + bounds.width * 0.5f;
    const auto y = bounds.y + bounds.height * 0.5f;
    if (kind == "back") {
        DrawCommand line;
        line.kind = DrawKind::Line;
        line.bounds = {c + bounds.width * 0.2f, y - bounds.height * 0.25f,
                       -bounds.width * 0.4f, bounds.height * 0.5f};
        line.color = color;
        line.thickness = std::max(1.0f, scale_ * 2.0f);
        frame_.ui.push_back(line);
    } else if (kind == "close") {
        for (int i = 0; i < 2; ++i) {
            DrawCommand line;
            line.kind = DrawKind::Line;
            line.bounds = i == 0 ? Rect{bounds.x, bounds.y, bounds.width, bounds.height}
                                 : Rect{bounds.x, bounds.bottom(), bounds.width, -bounds.height};
            line.color = color;
            line.thickness = std::max(1.0f, scale_ * 2.0f);
            frame_.ui.push_back(line);
        }
    } else {
        DrawCommand circle;
        circle.kind = DrawKind::Circle;
        circle.bounds = bounds;
        circle.color = color;
        frame_.ui.push_back(circle);
    }
}

} // namespace obsidian::ui
