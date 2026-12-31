#include "ui/screens.h"

namespace obsidian::ui {

void draw_screen(UiCanvas& canvas, const UiModel& model, const Settings& settings, const UiView& view) {
    switch (model.screen) {
    case Screen::MainMenu:
    case Screen::Play:
    case Screen::Servers:
    case Screen::AddServer:
    case Screen::CreateWorld:
    case Screen::Loading:
    case Screen::Disconnect:
        draw_menu_screen(canvas, model, settings, view);
        break;
    case Screen::Settings:
        draw_settings_screen(canvas, model, settings);
        break;
    case Screen::Game:
    case Screen::Pause:
    case Screen::Inventory:
    case Screen::CreativeInventory:
    case Screen::Chat:
    case Screen::PlayerList:
        draw_game_screen(canvas, model, settings, view, model.screen);
        break;
    }
}

} // namespace obsidian::ui
