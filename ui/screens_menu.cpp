#include "ui/screens.h"

#include <algorithm>
#include <string>

namespace obsidian::ui {
namespace {

void overlay(UiCanvas& canvas, Color color = kOverlay) {
    DrawCommand command;
    command.kind = DrawKind::Rectangle;
    command.bounds = {0, 0, static_cast<float>(canvas.width()), static_cast<float>(canvas.height())};
    command.color = color;
    canvas.frame().ui.push_back(command);
}

void title(UiCanvas& canvas, const std::string& value, float y, float scale = 2.0f) {
    canvas.text(value, {canvas.r(6), canvas.r(y), canvas.r(54), canvas.r(5)}, kText, scale);
}

void draw_main_menu(UiCanvas& canvas, const UiModel& model, const Settings& settings) {
    overlay(canvas, Color(10, 10, 10, 100));
    title(canvas, "OBSIDIAN", 4.5f, 3.0f);
    canvas.text("MINECRAFT BEDROCK CLIENT", {canvas.r(6.2f), canvas.r(10.2f), canvas.r(50), canvas.r(2)},
                kAccent, 1.0f);
    const auto x = canvas.r(6);
    const auto width = canvas.r(25);
    canvas.button({x, canvas.r(16), width, canvas.r(4.6f)}, "Play", UiAction::Play, "play", true);
    canvas.button({x, canvas.r(22), width, canvas.r(4.2f)}, "Settings", UiAction::Settings, "settings");
    canvas.button({x, canvas.r(27.5f), width, canvas.r(4.2f)}, "Quit", UiAction::Quit, "quit");
    canvas.text("Native C++20  /  Vulkan + touch", {x, canvas.r(35), canvas.r(28), canvas.r(2)}, kTextDim);
    canvas.text("v0.1.0  |  " + settings.player_name, {x, canvas.r(38), canvas.r(30), canvas.r(2)}, kTextDim);

    // Original block-character preview, drawn with the same native primitives as the HUD.
    const auto px = canvas.r(58);
    const auto py = canvas.r(12);
    canvas.panel({px, py, canvas.r(20), canvas.r(28)}, Color(30, 35, 31, 210), kEdge);
    canvas.panel({px + canvas.r(7), py + canvas.r(4), canvas.r(6), canvas.r(6)}, Color(190, 145, 110), kEdge);
    canvas.panel({px + canvas.r(6), py + canvas.r(10), canvas.r(8), canvas.r(9)}, Color(70, 125, 180), kEdge);
    canvas.panel({px + canvas.r(6.5f), py + canvas.r(19), canvas.r(2.5f), canvas.r(6)}, Color(65, 65, 70), kEdge);
    canvas.panel({px + canvas.r(11), py + canvas.r(19), canvas.r(2.5f), canvas.r(6)}, Color(65, 65, 70), kEdge);
    canvas.text("PLAYER PREVIEW", {px, py + canvas.r(25), canvas.r(20), canvas.r(2)}, kTextDim, 0.8f, true);
    if (!model.status.empty()) canvas.text(model.status, {canvas.r(6), canvas.r(43), canvas.r(75), canvas.r(2)}, kTextDim);
}

void draw_play(UiCanvas& canvas, const UiModel& model) {
    overlay(canvas);
    draw_header(canvas, "Play");
    const auto top = canvas.r(6.2f);
    const auto tab_width = canvas.r(15);
    canvas.tab({canvas.r(6), top, tab_width, canvas.r(3.2f)}, "Worlds", UiAction::Play, "worlds", true);
    canvas.tab({canvas.r(22), top, tab_width, canvas.r(3.2f)}, "Realms", UiAction::RealmStatus, "realms", false);
    canvas.tab({canvas.r(38), top, tab_width, canvas.r(3.2f)}, "Servers", UiAction::Servers, "servers", false);
    const auto body_y = top + canvas.r(4.5f);
    canvas.button({canvas.r(52), body_y, canvas.r(23), canvas.r(3.8f)}, "Create new world",
                  UiAction::CreateWorld, "create_world", true);
    canvas.button({canvas.r(52), body_y + canvas.r(4.5f), canvas.r(23), canvas.r(3.4f)}, "Import world",
                  UiAction::ImportWorld, "import_world");
    canvas.text("WORLDS", {canvas.r(6), body_y, canvas.r(40), canvas.r(2)}, kTextDim);
    const auto count = std::min<std::size_t>(model.worlds.size(), 5);
    for (std::size_t i = 0; i < count; ++i) {
        const auto y = body_y + canvas.r(3 + i * 5.2f);
        const auto row = canvas.rem_rect(6, 3 + i * 5.2f + 6.2f + 4.5f, 64, 4.6f);
        (void)y;
        canvas.panel(row, i == static_cast<std::size_t>(model.selected_world) ? kPanelLight : kPanel, kEdge);
        canvas.text(model.worlds[i].name, {row.x + canvas.r(1), row.y + canvas.r(0.5f), canvas.r(30), canvas.r(1.5f)}, kText);
        canvas.text("Seed " + model.worlds[i].seed + "  |  " + model.worlds[i].last_played,
                    {row.x + canvas.r(1), row.y + canvas.r(2.3f), canvas.r(40), canvas.r(1.2f)}, kTextDim, 0.8f);
        canvas.button({row.right() - canvas.r(10), row.y + canvas.r(0.6f), canvas.r(8.5f), row.height - canvas.r(1.2f)},
                      "Play", UiAction::JoinWorld, std::to_string(i), true);
    }
    if (model.worlds.empty()) canvas.text("No worlds here... yet!", {canvas.r(6), body_y + canvas.r(4), canvas.r(60), canvas.r(3)}, kTextDim, 1.0f, true);
}

void draw_servers(UiCanvas& canvas, const UiModel& model) {
    overlay(canvas);
    draw_header(canvas, "Servers");
    const auto top = canvas.r(6.2f);
    canvas.tab({canvas.r(6), top, canvas.r(15), canvas.r(3.2f)}, "Worlds", UiAction::Play, "worlds", false);
    canvas.tab({canvas.r(22), top, canvas.r(15), canvas.r(3.2f)}, "Realms", UiAction::RealmStatus, "realms", false);
    canvas.tab({canvas.r(38), top, canvas.r(15), canvas.r(3.2f)}, "Servers", UiAction::Servers, "servers", true);
    const auto body = canvas.rem_rect(6, 12, 75, 5);
    canvas.button({body.right() - canvas.r(16), body.y, canvas.r(15), canvas.r(3.8f)}, "Add server",
                  UiAction::AddServer, "add_server", true);
    canvas.text("SAVED SERVERS", {body.x, body.y + canvas.r(1), canvas.r(35), canvas.r(2)}, kTextDim);
    const auto row = canvas.rem_rect(6, 15, 75, 7);
    canvas.panel(row, kPanel, kEdge);
    canvas.text(model.server_name, {row.x + canvas.r(1), row.y + canvas.r(1), canvas.r(35), canvas.r(2)}, kText);
    canvas.text(model.server_address + ":" + std::to_string(model.server_port),
                {row.x + canvas.r(1), row.y + canvas.r(3.5f), canvas.r(45), canvas.r(1.5f)}, kTextDim, 0.8f);
    canvas.button({row.right() - canvas.r(12), row.y + canvas.r(1.5f), canvas.r(10), canvas.r(4)},
                  "Join", UiAction::JoinServer, "join_server", true);
    canvas.text(model.status, {row.x, row.bottom() + canvas.r(2), row.width, canvas.r(2)}, kTextDim);
}

void draw_add_server(UiCanvas& canvas, const UiModel& model) {
    overlay(canvas);
    draw_header(canvas, "Add Server");
    const auto x = canvas.r(12);
    const auto width = canvas.r(55);
    canvas.field({x, canvas.r(10), width, canvas.r(3.5f)}, "Server name", model.server_name, "server_name");
    canvas.field({x, canvas.r(17), width, canvas.r(3.5f)}, "Server address", model.server_address, "server_address");
    canvas.field({x, canvas.r(24), canvas.r(20), canvas.r(3.5f)}, "Port", model.server_port_input, "server_port");
    canvas.button({x, canvas.r(32), canvas.r(25), canvas.r(4)}, "Join server", UiAction::JoinServer, "join_server", true);
    canvas.button({x + canvas.r(28), canvas.r(32), canvas.r(25), canvas.r(4)}, "Cancel", UiAction::Back, "cancel");
    canvas.text("Bedrock port 19132 is the default.", {x, canvas.r(39), width, canvas.r(2)}, kTextDim);
}

void draw_create_world(UiCanvas& canvas, const UiModel& model) {
    overlay(canvas);
    draw_header(canvas, "Create New World");
    const auto x = canvas.r(12);
    const auto width = canvas.r(55);
    canvas.field({x, canvas.r(10), width, canvas.r(3.5f)}, "World name", model.world_name, "world_name");
    canvas.field({x, canvas.r(17), width, canvas.r(3.5f)}, "Seed", model.world_seed, "world_seed");
    canvas.button({x, canvas.r(25), canvas.r(25), canvas.r(4)}, "Create world", UiAction::CreateWorld, "create_world", true);
    canvas.button({x + canvas.r(28), canvas.r(25), canvas.r(25), canvas.r(4)}, "Cancel", UiAction::Back, "cancel");
    canvas.text("A deterministic native terrain generator is used for local worlds.",
                {x, canvas.r(32), width, canvas.r(3)}, kTextDim);
}

void draw_loading(UiCanvas& canvas, const UiModel& model) {
    overlay(canvas, Color(12, 12, 12, 230));
    title(canvas, "JOINING WORLD", 12, 2.0f);
    const auto bar = canvas.rem_rect(12, 23, 65, 2);
    canvas.panel(bar, kNeutral, kEdge);
    canvas.panel({bar.x, bar.y, bar.width * std::clamp(model.join_progress, 0.0f, 1.0f), bar.height}, kAccent, kAccent);
    canvas.text(model.status, {canvas.r(12), canvas.r(28), canvas.r(65), canvas.r(2)}, kTextDim, 1.0f, true);
}

void draw_disconnect(UiCanvas& canvas, const UiModel& model) {
    overlay(canvas);
    const auto panel = canvas.rem_rect(17, 12, 52, 25);
    canvas.panel(panel, kPanel, kEdge);
    canvas.text("Disconnected", {panel.x, panel.y + canvas.r(2), panel.width, canvas.r(3)}, kText, 1.5f, true);
    canvas.text(model.disconnect_reason.empty() ? model.status : model.disconnect_reason,
                {panel.x + canvas.r(2), panel.y + canvas.r(7), panel.width - canvas.r(4), canvas.r(5)}, kTextDim, 1.0f, true);
    canvas.button({panel.x + canvas.r(3), panel.bottom() - canvas.r(7), canvas.r(21), canvas.r(4)},
                  "Reconnect", UiAction::Reconnect, "reconnect", true);
    canvas.button({panel.x + canvas.r(27), panel.bottom() - canvas.r(7), canvas.r(21), canvas.r(4)},
                  "Back to menu", UiAction::Back, "back_menu");
}

} // namespace

void draw_menu_screen(UiCanvas& canvas, const UiModel& model, const Settings& settings, const UiView& view) {
    switch (model.screen) {
    case Screen::MainMenu: draw_main_menu(canvas, model, settings); break;
    case Screen::Play: draw_play(canvas, model); break;
    case Screen::Servers: draw_servers(canvas, model); break;
    case Screen::AddServer: draw_add_server(canvas, model); break;
    case Screen::CreateWorld: draw_create_world(canvas, model); break;
    case Screen::Loading: draw_loading(canvas, model); break;
    case Screen::Disconnect: draw_disconnect(canvas, model); break;
    default: break;
    }
    (void)view;
}

void draw_header(UiCanvas& canvas, const std::string& title_text, UiAction back) {
    const auto height = canvas.r(4.4f);
    canvas.panel({0, 0, static_cast<float>(canvas.width()), height}, kPanelLight, kEdge);
    canvas.text(title_text, {canvas.r(6), 0, static_cast<float>(canvas.width()) - canvas.r(12), height},
                kText, 1.2f, true);
    if (back != UiAction::None) {
        const auto bounds = canvas.rem_rect(0.5f, 0.5f, 3.5f, 3.4f);
        canvas.button(bounds, "<", back, "back");
    }
}

void draw_screen(UiCanvas& canvas, const UiModel& model, const Settings& settings, const UiView& view);

} // namespace obsidian::ui
