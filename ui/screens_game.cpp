#include "ui/screens.h"

#include "gameplay/player.h"
#include "inventory/inventory.h"
#include "world/block.h"

#include <algorithm>
#include <string>

namespace obsidian::ui {
namespace {

void game_overlay(UiCanvas& canvas, Color color = kOverlay) {
    DrawCommand command;
    command.kind = DrawKind::Rectangle;
    command.bounds = {0, 0, static_cast<float>(canvas.width()), static_cast<float>(canvas.height())};
    command.color = color;
    canvas.frame().ui.push_back(command);
}

std::string item_label(std::uint32_t id) {
    const auto* definition = BlockRegistry::instance().get(id);
    if (!definition) return id == 1000 ? "Pick" : id == 1001 ? "Sticks" : id == 1100 ? "Apple" : "Item";
    std::string name = definition->name;
    const auto colon = name.find(':');
    if (colon != std::string::npos) name = name.substr(colon + 1);
    if (name == "grass_block") return "Grass";
    if (name == "oak_planks") return "Planks";
    if (name == "cobblestone") return "Cobble";
    if (name == "crafting_table") return "Table";
    return name.substr(0, std::min<std::size_t>(name.size(), 8));
}

void draw_hud(UiCanvas& canvas, const UiModel& model, const Settings& settings, const UiView& view) {
    Inventory fallback_inventory;
    const auto& input_inventory = view.inventory ? *view.inventory : fallback_inventory;
    const auto center_x = canvas.width() * 0.5f;
    const auto center_y = canvas.height() * 0.5f;
    canvas.line({center_x - canvas.r(1), center_y, canvas.r(2), 0}, kText);
    canvas.line({center_x, center_y - canvas.r(1), 0, canvas.r(2)}, kText);
    const auto hotbar_width = canvas.r(38);
    const auto hotbar_x = center_x - hotbar_width * 0.5f;
    const auto hotbar_y = canvas.height() - canvas.r(5.5f);
    for (int i = 0; i < 9; ++i) {
        const auto bounds = Rect{hotbar_x + i * canvas.r(4.2f), hotbar_y, canvas.r(3.8f), canvas.r(3.8f)};
        const auto& stack = input_inventory.slot(static_cast<std::size_t>(i));
        canvas.slot(bounds, item_label(stack.item_id), std::to_string(i), UiAction::SelectHotbar,
                    input_inventory.selected_slot() == i, stack.count);
    }
    if (view.player) {
        const auto health = Rect{canvas.r(2), canvas.r(6), canvas.r(12), canvas.r(1.2f)};
        canvas.panel(health, kDanger, kDanger);
        canvas.panel({health.x, health.y, health.width * view.player->health() / 20.0f, health.height}, kAccent, kAccent);
        canvas.text("HP " + std::to_string(static_cast<int>(view.player->health())),
                    {health.x, health.y - canvas.r(2), health.width, canvas.r(1.5f)}, kText, 0.8f);
    }
    canvas.button({canvas.width() - canvas.r(5), canvas.r(1), canvas.r(4), canvas.r(3)}, "II", UiAction::Pause, "pause");
    canvas.button({canvas.width() - canvas.r(10), canvas.r(1), canvas.r(4), canvas.r(3)}, "E", UiAction::Inventory, "inventory");
    if (settings.show_fps && view.stats) {
        canvas.text(std::to_string(static_cast<int>(view.fps)) + " FPS  " +
                    std::to_string(view.stats->triangles) + " tris",
                    {canvas.r(1), canvas.r(1), canvas.r(20), canvas.r(2)}, kText, 0.8f);
    }
    if (!model.chat_lines.empty()) {
        const auto count = std::min<std::size_t>(model.chat_lines.size(), 5);
        for (std::size_t i = 0; i < count; ++i) {
            canvas.text(model.chat_lines[model.chat_lines.size() - count + i],
                        {canvas.r(1), canvas.height() - canvas.r(8 + (count - i) * 1.8f), canvas.r(55), canvas.r(1.5f)},
                        kText, 0.8f);
        }
    }
    if (settings.touch_controls) {
        const auto center_x = canvas.r(8);
        const auto center_y = canvas.height() - canvas.r(10);
        const auto size = canvas.r(3);
        const auto joystick = Rect{center_x - canvas.r(5), center_y - canvas.r(5),
                                   canvas.r(10), canvas.r(10)};
        canvas.circle(joystick, Color(30, 30, 30, 130), kTextDim);
        canvas.button({center_x - size * 0.5f, center_y - canvas.r(6), size, size},
                      "W", UiAction::TouchForward, "touch_forward");
        canvas.button({center_x - size * 0.5f, center_y + canvas.r(3), size, size},
                      "S", UiAction::TouchBack, "touch_back");
        canvas.button({center_x - canvas.r(6), center_y - size * 0.5f, size, size},
                      "A", UiAction::TouchLeft, "touch_left");
        canvas.button({center_x + canvas.r(3), center_y - size * 0.5f, size, size},
                      "D", UiAction::TouchRight, "touch_right");
        canvas.button({canvas.width() - canvas.r(8), canvas.height() - canvas.r(13), canvas.r(5), canvas.r(5)}, "Jump",
                      UiAction::TouchJump, "touch_jump", true);
        canvas.button({canvas.width() - canvas.r(14), canvas.height() - canvas.r(12), canvas.r(5), canvas.r(5)}, "Use",
                      UiAction::TouchUse, "touch_use");
        canvas.button({canvas.width() - canvas.r(8), canvas.height() - canvas.r(20), canvas.r(5), canvas.r(5)}, "Hit",
                      UiAction::TouchAttack, "touch_attack");
    }
    (void)model;
}

void draw_pause(UiCanvas& canvas, const UiModel& model, const UiView& view) {
    game_overlay(canvas);
    const auto panel = canvas.rem_rect(25, 5, 42, 37);
    canvas.panel(panel, kPanel, kEdge);
    canvas.text("Game menu", {panel.x, panel.y + canvas.r(2), panel.width, canvas.r(3)}, kText, 1.5f, true);
    const auto x = panel.x + canvas.r(5);
    const auto width = panel.width - canvas.r(10);
    canvas.button({x, panel.y + canvas.r(7), width, canvas.r(3.8f)}, "Back to game", UiAction::Resume, "resume", true);
    canvas.button({x, panel.y + canvas.r(12), width, canvas.r(3.5f)}, "Settings", UiAction::Settings, "settings");
    canvas.button({x, panel.y + canvas.r(17), width, canvas.r(3.5f)}, "Inventory", UiAction::Inventory, "inventory");
    canvas.button({x, panel.y + canvas.r(22), width, canvas.r(3.5f)}, "Players && chat",
                  UiAction::PlayerList, "players");
    canvas.button({x, panel.y + canvas.r(27), width, canvas.r(3.5f)}, "Save and quit", UiAction::SaveAndQuit, "save_quit");
    (void)model; (void)view;
}

void draw_inventory(UiCanvas& canvas, const UiModel& model, const UiView& view) {
    game_overlay(canvas);
    const auto panel = canvas.rem_rect(12, 4, 67, 39);
    canvas.panel(panel, kPanel, kEdge);
    canvas.text("Inventory", {panel.x, panel.y + canvas.r(1), panel.width, canvas.r(2.5f)}, kText, 1.2f, true);
    if (view.inventory) {
        for (int i = 0; i < 36; ++i) {
            const auto column = i % 9;
            const auto row = i / 9;
            const auto bounds = Rect{panel.x + canvas.r(2) + column * canvas.r(7),
                                     panel.y + canvas.r(5) + row * canvas.r(6), canvas.r(6.2f), canvas.r(5.2f)};
            const auto& stack = view.inventory->slot(static_cast<std::size_t>(i));
            canvas.slot(bounds, item_label(stack.item_id), std::to_string(i), UiAction::InventorySlot,
                        view.inventory->selected_slot() == i && i < 9, stack.count);
        }
    }
    canvas.button({panel.x + canvas.r(2), panel.bottom() - canvas.r(5), canvas.r(18), canvas.r(3.5f)},
                  "Craft", UiAction::Craft, "craft", true);
    canvas.button({panel.x + canvas.r(22), panel.bottom() - canvas.r(5), canvas.r(18), canvas.r(3.5f)},
                  "Creative", UiAction::CreativeInventory, "creative");
    canvas.button({panel.right() - canvas.r(12), panel.bottom() - canvas.r(5), canvas.r(9), canvas.r(3.5f)},
                  "Close", UiAction::Close, "close");
    (void)model;
}

void draw_creative(UiCanvas& canvas, const UiModel& model, const UiView& view) {
    game_overlay(canvas);
    const auto panel = canvas.rem_rect(8, 3, 75, 42);
    canvas.panel(panel, kPanel, kEdge);
    canvas.text("Creative inventory", {panel.x, panel.y + canvas.r(1), panel.width, canvas.r(2.5f)}, kText, 1.2f, true);
    const auto& definitions = BlockRegistry::instance().definitions();
    const auto count = std::min<std::size_t>(definitions.size(), 36);
    for (std::size_t i = 0; i < count; ++i) {
        const auto column = i % 9;
        const auto row = i / 9;
        const auto bounds = Rect{panel.x + canvas.r(2) + column * canvas.r(8),
                                 panel.y + canvas.r(5) + row * canvas.r(5.5f), canvas.r(7), canvas.r(4.8f)};
        canvas.slot(bounds, item_label(definitions[i].id), std::to_string(definitions[i].id), UiAction::GiveItem);
    }
    canvas.button({panel.right() - canvas.r(12), panel.bottom() - canvas.r(4.5f), canvas.r(9), canvas.r(3)},
                  "Close", UiAction::Close, "close");
    (void)model; (void)view;
}

void draw_chat(UiCanvas& canvas, const UiModel& model) {
    game_overlay(canvas, Color(0, 0, 0, 80));
    const auto panel = canvas.rem_rect(4, 28, 76, 14);
    canvas.panel(panel, Color(20, 20, 20, 230), kEdge);
    const auto count = std::min<std::size_t>(model.chat_lines.size(), 4);
    for (std::size_t i = 0; i < count; ++i)
        canvas.text(model.chat_lines[model.chat_lines.size() - count + i],
                    {panel.x + canvas.r(1), panel.y + canvas.r(1 + i * 1.8f), panel.width - canvas.r(2), canvas.r(1.5f)}, kText, 0.8f);
    canvas.field({panel.x + canvas.r(1), panel.bottom() - canvas.r(4), panel.width - canvas.r(15), canvas.r(3)},
                 "Chat", model.chat_draft, "chat_input");
    canvas.button({panel.right() - canvas.r(13), panel.bottom() - canvas.r(4), canvas.r(11), canvas.r(3)},
                  "Send", UiAction::SendChat, "send_chat", true);
}

void draw_players(UiCanvas& canvas, const UiModel& model) {
    game_overlay(canvas);
    const auto panel = canvas.rem_rect(20, 7, 52, 32);
    canvas.panel(panel, kPanel, kEdge);
    canvas.text("Player list", {panel.x, panel.y + canvas.r(1), panel.width, canvas.r(2.5f)}, kText, 1.2f, true);
    for (std::size_t i = 0; i < std::min<std::size_t>(model.player_list.size(), 10); ++i)
        canvas.text(model.player_list[i], {panel.x + canvas.r(2), panel.y + canvas.r(5 + i * 2), panel.width - canvas.r(4), canvas.r(1.5f)}, kText);
    canvas.button({panel.right() - canvas.r(12), panel.bottom() - canvas.r(4), canvas.r(9), canvas.r(3)},
                  "Close", UiAction::Close, "close");
}

} // namespace

void draw_game_screen(UiCanvas& canvas, const UiModel& model, const Settings& settings, const UiView& view, Screen screen) {
    switch (screen) {
    case Screen::Game: draw_hud(canvas, model, settings, view); break;
    case Screen::Pause: draw_pause(canvas, model, view); break;
    case Screen::Inventory: draw_inventory(canvas, model, view); break;
    case Screen::CreativeInventory: draw_creative(canvas, model, view); break;
    case Screen::Chat: draw_chat(canvas, model); break;
    case Screen::PlayerList: draw_players(canvas, model); break;
    default: break;
    }
}

} // namespace obsidian::ui
