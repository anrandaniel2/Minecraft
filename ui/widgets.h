#pragma once

#include "engine/input.h"
#include "renderer/renderer_types.h"
#include "ui/model.h"
#include "ui/theme.h"

#include <functional>
#include <string>
#include <vector>

namespace obsidian::ui {

enum class HitKind { Button, Slider, TextField, Slot };

struct HitRegion {
    Rect bounds;
    UiAction action = UiAction::None;
    std::string id;
    HitKind kind = HitKind::Button;
    float minimum = 0.0f;
    float maximum = 1.0f;
    int value = 0;
};

class UiCanvas {
public:
    UiCanvas(RenderFrame& frame, const InputState& input, float scale);

    float r(float rem) const { return rem * 16.0f * scale_; }
    Rect rem_rect(float x, float y, float width, float height) const {
        return {x * 16.0f * scale_, y * 16.0f * scale_, width * 16.0f * scale_, height * 16.0f * scale_};
    }
    void text(const std::string& value, const Rect& bounds, Color color = kText,
              float scale = 1.0f, bool centered = false);
    void panel(const Rect& bounds, Color fill = kPanel, Color border = kEdge);
    void button(const Rect& bounds, const std::string& label, UiAction action,
                const std::string& id = {}, bool primary = false, bool enabled = true);
    void tab(const Rect& bounds, const std::string& label, UiAction action,
             const std::string& id, bool selected);
    void slider(const Rect& bounds, const std::string& label, const std::string& value,
                const std::string& id, float minimum, float maximum, int current);
    void toggle(const Rect& bounds, const std::string& label, const std::string& id, bool value);
    void field(const Rect& bounds, const std::string& label, const std::string& value,
               const std::string& id);
    void slot(const Rect& bounds, const std::string& label, const std::string& id,
              UiAction action, bool selected = false, int count = 0);
    void separator(const Rect& bounds);
    void icon(const Rect& bounds, const std::string& kind, Color color = kText);

    const std::vector<HitRegion>& hits() const { return hits_; }
    RenderFrame& frame() { return frame_; }
    void line(const Rect& bounds, Color color, float thickness = 1.0f);
    void circle(const Rect& bounds, Color color, Color border = Color(0, 0, 0, 0));
    float scale() const { return scale_; }
    int width() const { return static_cast<int>(frame_.camera.width); }
    int height() const { return static_cast<int>(frame_.camera.height); }

private:
    bool hovered(const Rect& bounds) const;
    bool pressed(const Rect& bounds) const;
    void hit(const Rect& bounds, UiAction action, const std::string& id,
             HitKind kind = HitKind::Button, float minimum = 0.0f, float maximum = 1.0f,
             int value = 0);

    RenderFrame& frame_;
    const InputState& input_;
    float scale_ = 1.0f;
    std::vector<HitRegion> hits_;
};

} // namespace obsidian::ui
