#pragma once

#include "engine/input.h"
#include "ui/model.h"
#include "ui/screens.h"

#include <functional>
#include <string>

namespace obsidian::ui {

class UiManager {
public:
    using ActionHandler = std::function<void(UiAction, const std::string&)>;

    UiManager(Settings& settings, UiModel& model, ActionHandler handler = {});

    bool handle_input(const InputState& input);
    void render(RenderFrame& frame, const InputState& input, const UiView& view);
    void activate(UiAction action, const std::string& id = {});
    void set_action_handler(ActionHandler handler) { handler_ = std::move(handler); }
    bool wants_text_input() const { return !model_.focused_field.empty(); }
    std::vector<UiAction> held_actions(const InputState& input) const;
    bool touch_over_ui(const InputState& input, std::uint32_t pointer_id) const;
    const UiModel& model() const { return model_; }
    UiModel& model() { return model_; }

private:
    void open(Screen screen);
    void go_back();
    void set_slider(const HitRegion& hit, float x, float width);
    void apply_toggle(const std::string& id);
    void append_text(const std::string& text);
    void send_chat();
    const HitRegion* find_hit(float x, float y) const;

    Settings& settings_;
    UiModel& model_;
    ActionHandler handler_;
    std::vector<HitRegion> hits_;
    std::string active_slider_;
    int active_slider_pointer_ = -1;
    bool quit_armed_ = false;
};

} // namespace obsidian::ui
