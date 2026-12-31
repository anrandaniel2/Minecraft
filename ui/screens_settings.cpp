#include "ui/screens.h"

#include <string>

namespace obsidian::ui {
namespace {

void settings_nav(UiCanvas& canvas, const UiModel& model) {
    const auto x = canvas.r(4);
    const auto y = canvas.r(7);
    const auto width = canvas.r(16);
    canvas.button({x, y, width, canvas.r(3.5f)}, "General",
                  model.settings_page == SettingsPage::General ? UiAction::SettingsGeneral : UiAction::SettingsGeneral,
                  "settings_general", model.settings_page == SettingsPage::General);
    canvas.button({x, y + canvas.r(5), width, canvas.r(3.5f)}, "Video", UiAction::SettingsVideo,
                  "settings_video", model.settings_page == SettingsPage::Video);
    canvas.button({x, y + canvas.r(10), width, canvas.r(3.5f)}, "Audio", UiAction::SettingsAudio,
                  "settings_audio", model.settings_page == SettingsPage::Audio);
    canvas.button({x, y + canvas.r(15), width, canvas.r(3.5f)}, "Controls", UiAction::SettingsControls,
                  "settings_controls", model.settings_page == SettingsPage::Controls);
    canvas.button({x, y + canvas.r(20), width, canvas.r(3.5f)}, "Touch", UiAction::SettingsTouch,
                  "settings_touch", model.settings_page == SettingsPage::Touch);
}

void draw_general(UiCanvas& canvas, const UiModel& model, const Settings& settings) {
    const auto x = canvas.r(23);
    const auto width = canvas.r(52);
    float y = 7.0f;
    canvas.field({x, canvas.r(y + 1.5f), width, canvas.r(3.2f)}, "Player name", settings.player_name, "player_name");
    y += 6;
    canvas.slider({x, canvas.r(y), width, canvas.r(3.5f)}, "Render distance", std::to_string(settings.render_distance),
                  "render_distance", 2, 32, settings.render_distance); y += 5;
    canvas.slider({x, canvas.r(y), width, canvas.r(3.5f)}, "GUI scale", std::to_string(settings.gui_scale_percent) + "%",
                  "gui_scale", 50, 200, settings.gui_scale_percent); y += 5;
    canvas.toggle({x, canvas.r(y), width, canvas.r(3.5f)}, "Show FPS", "show_fps", settings.show_fps); y += 5;
    canvas.toggle({x, canvas.r(y), width, canvas.r(3.5f)}, "Fullscreen", "fullscreen", settings.fullscreen); y += 5;
    canvas.button({x, canvas.r(y), canvas.r(20), canvas.r(3.5f)}, "Reset settings", UiAction::ResetSettings, "reset_settings");
    (void)model;
}

void draw_video(UiCanvas& canvas, const UiModel& model, const Settings& settings) {
    const auto x = canvas.r(23);
    const auto width = canvas.r(52);
    float y = 7.0f;
    canvas.slider({x, canvas.r(y), width, canvas.r(3.5f)}, "Render scale", std::to_string(settings.render_scale_percent) + "%",
                  "render_scale", 25, 200, settings.render_scale_percent); y += 5;
    canvas.slider({x, canvas.r(y), width, canvas.r(3.5f)}, "Field of view", std::to_string(static_cast<int>(settings.field_of_view)),
                  "fov", 30, 120, static_cast<int>(settings.field_of_view)); y += 5;
    canvas.toggle({x, canvas.r(y), width, canvas.r(3.5f)}, "Fancy graphics", "fancy_graphics", settings.fancy_graphics); y += 5;
    canvas.toggle({x, canvas.r(y), width, canvas.r(3.5f)}, "Smooth lighting", "smooth_lighting", settings.smooth_lighting); y += 5;
    canvas.toggle({x, canvas.r(y), width, canvas.r(3.5f)}, "Render clouds", "render_clouds", settings.render_clouds); y += 5;
    canvas.toggle({x, canvas.r(y), width, canvas.r(3.5f)}, "VSync", "vsync", settings.vsync); y += 5;
    canvas.button({x, canvas.r(y), canvas.r(25), canvas.r(3.5f)}, std::string("Graphics API: ") +
                  (settings.graphics_api == GraphicsApi::Vulkan ? "Vulkan" : settings.graphics_api == GraphicsApi::Software ? "Software" : "Automatic"),
                  UiAction::None, "graphics_api");
    (void)model;
}

void draw_audio(UiCanvas& canvas, const UiModel& model, const Settings& settings) {
    const auto x = canvas.r(23);
    const auto width = canvas.r(52);
    float y = 8.0f;
    canvas.slider({x, canvas.r(y), width, canvas.r(3.5f)}, "Master volume", std::to_string(static_cast<int>(settings.master_volume * 100)),
                  "master_volume", 0, 100, static_cast<int>(settings.master_volume * 100)); y += 6;
    canvas.slider({x, canvas.r(y), width, canvas.r(3.5f)}, "Music volume", std::to_string(static_cast<int>(settings.music_volume * 100)),
                  "music_volume", 0, 100, static_cast<int>(settings.music_volume * 100)); y += 6;
    canvas.slider({x, canvas.r(y), width, canvas.r(3.5f)}, "Sound volume", std::to_string(static_cast<int>(settings.sound_volume * 100)),
                  "sound_volume", 0, 100, static_cast<int>(settings.sound_volume * 100)); y += 6;
    canvas.text("Native audio output uses the platform audio backend.", {x, canvas.r(y), width, canvas.r(3)}, kTextDim);
    (void)model;
}

void draw_controls(UiCanvas& canvas, const UiModel& model, const Settings& settings) {
    const auto x = canvas.r(23);
    const auto width = canvas.r(52);
    float y = 7.0f;
    canvas.slider({x, canvas.r(y), width, canvas.r(3.5f)}, "Mouse sensitivity", std::to_string(static_cast<int>(settings.mouse_sensitivity * 100)),
                  "mouse_sensitivity", 10, 300, static_cast<int>(settings.mouse_sensitivity * 100)); y += 5;
    canvas.slider({x, canvas.r(y), width, canvas.r(3.5f)}, "Touch sensitivity", std::to_string(static_cast<int>(settings.touch_sensitivity * 100)),
                  "touch_sensitivity", 10, 300, static_cast<int>(settings.touch_sensitivity * 100)); y += 5;
    canvas.toggle({x, canvas.r(y), width, canvas.r(3.5f)}, "Auto-jump", "auto_jump", settings.auto_jump); y += 5;
    canvas.toggle({x, canvas.r(y), width, canvas.r(3.5f)}, "Tap to sprint", "tap_to_sprint", settings.tap_to_sprint); y += 5;
    canvas.toggle({x, canvas.r(y), width, canvas.r(3.5f)}, "Invert Y axis", "invert_y", settings.invert_y); y += 5;
    canvas.text("WASD move  |  Space jump  |  Shift sneak", {x, canvas.r(y), width, canvas.r(2)}, kTextDim);
    canvas.text("E inventory  |  T chat  |  Esc pause", {x, canvas.r(y + 3), width, canvas.r(2)}, kTextDim);
    (void)model;
}

void draw_touch(UiCanvas& canvas, const UiModel& model, const Settings& settings) {
    const auto x = canvas.r(23);
    const auto width = canvas.r(52);
    float y = 7.0f;
    canvas.toggle({x, canvas.r(y), width, canvas.r(3.5f)}, "Touch controls", "touch_controls", settings.touch_controls); y += 5;
    canvas.toggle({x, canvas.r(y), width, canvas.r(3.5f)}, "Auto-jump", "auto_jump", settings.auto_jump); y += 5;
    canvas.toggle({x, canvas.r(y), width, canvas.r(3.5f)}, "Tap to toggle sprint", "tap_to_sprint", settings.tap_to_sprint); y += 5;
    canvas.slider({x, canvas.r(y), width, canvas.r(3.5f)}, "Look sensitivity", std::to_string(static_cast<int>(settings.touch_sensitivity * 100)),
                  "touch_sensitivity", 10, 300, static_cast<int>(settings.touch_sensitivity * 100)); y += 5;
    canvas.button({x, canvas.r(y), canvas.r(25), canvas.r(3.5f)}, "Touch layout: Survival",
                  UiAction::None, "touch_layout");
    canvas.text("Left stick moves; drag elsewhere to look.", {x, canvas.r(y + 5), width, canvas.r(2)}, kTextDim);
    (void)model;
}

} // namespace

void draw_settings_screen(UiCanvas& canvas, const UiModel& model, const Settings& settings) {
    DrawCommand shade;
    shade.kind = DrawKind::Rectangle;
    shade.bounds = {0, 0, static_cast<float>(canvas.width()), static_cast<float>(canvas.height())};
    shade.color = kOverlay;
    canvas.frame().ui.push_back(shade);
    draw_header(canvas, "Settings");
    settings_nav(canvas, model);
    switch (model.settings_page) {
    case SettingsPage::General: draw_general(canvas, model, settings); break;
    case SettingsPage::Video: draw_video(canvas, model, settings); break;
    case SettingsPage::Audio: draw_audio(canvas, model, settings); break;
    case SettingsPage::Controls: draw_controls(canvas, model, settings); break;
    case SettingsPage::Touch: draw_touch(canvas, model, settings); break;
    }
}

} // namespace obsidian::ui
