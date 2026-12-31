#pragma once

#include "ui/widgets.h"

namespace obsidian::ui {

void draw_screen(UiCanvas& canvas, const UiModel& model, const Settings& settings, const UiView& view);
void draw_menu_screen(UiCanvas& canvas, const UiModel& model, const Settings& settings, const UiView& view);
void draw_settings_screen(UiCanvas& canvas, const UiModel& model, const Settings& settings);
void draw_game_screen(UiCanvas& canvas, const UiModel& model, const Settings& settings,
                      const UiView& view, Screen screen);
void draw_header(UiCanvas& canvas, const std::string& title, UiAction back = UiAction::Back);

} // namespace obsidian::ui
