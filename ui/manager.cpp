#include "ui/manager.h"

#include "generation/generator.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

namespace obsidian::ui {

UiManager::UiManager(Settings& settings, UiModel& model, ActionHandler handler)
    : settings_(settings), model_(model), handler_(std::move(handler)) {}

const HitRegion* UiManager::find_hit(float x, float y) const {
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
        if (it->bounds.contains(x, y)) return &*it;
    }
    return nullptr;
}

void UiManager::open(Screen screen) {
    if (model_.screen != screen) model_.previous_screen = model_.screen;
    model_.screen = screen;
    model_.focused_field.clear();
    active_slider_.clear();
    active_slider_pointer_ = -1;
}

void UiManager::go_back() {
    switch (model_.screen) {
    case Screen::Settings:
        model_.screen = model_.previous_screen == Screen::Game || model_.previous_screen == Screen::Pause
                            ? model_.previous_screen : Screen::MainMenu;
        break;
    case Screen::Play:
    case Screen::Servers:
    case Screen::AddServer:
    case Screen::CreateWorld:
        model_.screen = Screen::MainMenu;
        break;
    case Screen::Inventory:
    case Screen::CreativeInventory:
    case Screen::Chat:
    case Screen::PlayerList:
        model_.screen = model_.previous_screen == Screen::Pause ? Screen::Pause : Screen::Game;
        break;
    case Screen::Pause:
        model_.screen = Screen::Game;
        break;
    case Screen::Disconnect:
        model_.screen = Screen::MainMenu;
        break;
    default:
        model_.screen = Screen::MainMenu;
        break;
    }
    model_.focused_field.clear();
    active_slider_.clear();
    active_slider_pointer_ = -1;
}

void UiManager::apply_toggle(const std::string& id) {
    if (id == "show_fps") settings_.show_fps = !settings_.show_fps;
    else if (id == "fullscreen") settings_.fullscreen = !settings_.fullscreen;
    else if (id == "fancy_graphics") settings_.fancy_graphics = !settings_.fancy_graphics;
    else if (id == "smooth_lighting") settings_.smooth_lighting = !settings_.smooth_lighting;
    else if (id == "render_clouds") settings_.render_clouds = !settings_.render_clouds;
    else if (id == "vsync") settings_.vsync = !settings_.vsync;
    else if (id == "touch_controls") settings_.touch_controls = !settings_.touch_controls;
    else if (id == "auto_jump") settings_.auto_jump = !settings_.auto_jump;
    else if (id == "tap_to_sprint") settings_.tap_to_sprint = !settings_.tap_to_sprint;
    else if (id == "invert_y") settings_.invert_y = !settings_.invert_y;
    else if (id == "graphics_api") {
        settings_.graphics_api = settings_.graphics_api == GraphicsApi::Automatic ? GraphicsApi::Vulkan :
                                 settings_.graphics_api == GraphicsApi::Vulkan ? GraphicsApi::Software : GraphicsApi::Automatic;
    } else if (id == "touch_layout") {
        model_.status = "Survival touch layout active";
    } else {
        return;
    }
    settings_.clamp();
    if (handler_) handler_(UiAction::None, "settings_changed");
}

void UiManager::set_slider(const HitRegion& hit, float x, float width) {
    const auto amount = width > 0.0f ? std::clamp((x - hit.bounds.x) / width, 0.0f, 1.0f) : 0.0f;
    const auto value = hit.minimum + (hit.maximum - hit.minimum) * amount;
    const auto rounded = std::lround(value);
    if (hit.id == "render_distance") settings_.render_distance = static_cast<int>(rounded);
    else if (hit.id == "gui_scale") settings_.gui_scale_percent = static_cast<int>(rounded);
    else if (hit.id == "render_scale") settings_.render_scale_percent = static_cast<int>(rounded);
    else if (hit.id == "fov") settings_.field_of_view = static_cast<float>(rounded);
    else if (hit.id == "master_volume") settings_.master_volume = static_cast<float>(rounded) / 100.0f;
    else if (hit.id == "music_volume") settings_.music_volume = static_cast<float>(rounded) / 100.0f;
    else if (hit.id == "sound_volume") settings_.sound_volume = static_cast<float>(rounded) / 100.0f;
    else if (hit.id == "mouse_sensitivity") settings_.mouse_sensitivity = static_cast<float>(rounded) / 100.0f;
    else if (hit.id == "touch_sensitivity") settings_.touch_sensitivity = static_cast<float>(rounded) / 100.0f;
    else return;
    settings_.clamp();
    if (handler_) handler_(UiAction::None, "settings_changed");
}

void UiManager::append_text(const std::string& text) {
    const auto& field = model_.focused_field;
    if (field.empty()) return;
    auto append_to = [&](std::string& target, std::size_t maximum, bool digits_only = false) {
        for (const char c : text) {
            if (digits_only && !std::isdigit(static_cast<unsigned char>(c))) continue;
            if (target.size() < maximum && c >= 32 && c != 127) target.push_back(c);
        }
    };
    if (field == "server_name") append_to(model_.server_name, 32);
    else if (field == "server_address") append_to(model_.server_address, 255);
    else if (field == "server_port") append_to(model_.server_port_input, 5, true);
    else if (field == "world_name") append_to(model_.world_name, 32);
    else if (field == "world_seed") append_to(model_.world_seed, 32);
    else if (field == "chat_input") append_to(model_.chat_draft, 256);
    else if (field == "player_name") append_to(settings_.player_name, 16);
}

void UiManager::send_chat() {
    if (model_.chat_draft.empty()) return;
    if (handler_) handler_(UiAction::SendChat, model_.chat_draft);
    model_.chat_lines.push_back(settings_.player_name + ": " + model_.chat_draft);
    model_.chat_draft.clear();
    model_.focused_field.clear();
    model_.screen = Screen::Game;
}

void UiManager::activate(UiAction action, const std::string& id) {
    // Toggle and special controls use action None but still have a functional hit region.
    if (action == UiAction::None) {
        apply_toggle(id);
        return;
    }
    switch (action) {
    case UiAction::Play: open(Screen::Play); break;
    case UiAction::Servers: open(Screen::Servers); break;
    case UiAction::Settings:
        open(Screen::Settings);
        model_.settings_page = SettingsPage::General;
        break;
    case UiAction::SettingsGeneral: model_.settings_page = SettingsPage::General; open(Screen::Settings); break;
    case UiAction::SettingsVideo: model_.settings_page = SettingsPage::Video; open(Screen::Settings); break;
    case UiAction::SettingsAudio: model_.settings_page = SettingsPage::Audio; open(Screen::Settings); break;
    case UiAction::SettingsControls: model_.settings_page = SettingsPage::Controls; open(Screen::Settings); break;
    case UiAction::SettingsTouch: model_.settings_page = SettingsPage::Touch; open(Screen::Settings); break;
    case UiAction::Back: go_back(); break;
    case UiAction::CreateWorld:
        if (model_.screen == Screen::CreateWorld) {
            WorldOptions options;
            options.name = model_.world_name;
            options.seed = std::strtoull(model_.world_seed.c_str(), nullptr, 10);
            model_.status = "Creating " + options.name;
            model_.join_progress = 0.0f;
            open(Screen::Loading);
            if (handler_) handler_(UiAction::JoinWorld, "create_world");
        } else open(Screen::CreateWorld);
        break;
    case UiAction::JoinWorld:
        model_.join_progress = 0.0f;
        model_.status = "Loading chunks";
        open(Screen::Loading);
        if (handler_) handler_(action, id);
        break;
    case UiAction::JoinServer:
        model_.join_progress = 0.0f;
        model_.status = "Connecting to " + model_.server_address;
        open(Screen::Loading);
        if (handler_) handler_(action, id);
        break;
    case UiAction::AddServer: open(Screen::AddServer); break;
    case UiAction::SaveServer:
        if (handler_) handler_(action, id);
        model_.status = "Server saved";
        model_.screen = Screen::Servers;
        break;
    case UiAction::ImportWorld:
        model_.status = "Choose a world or resource pack in Android storage";
        if (handler_) handler_(action, id);
        break;
    case UiAction::RealmStatus:
        model_.status = "Realms require Microsoft account authentication";
        if (handler_) handler_(action, id);
        break;
    case UiAction::LANStatus:
        model_.status = "LAN discovery is available on the local network";
        if (handler_) handler_(action, id);
        break;
    case UiAction::Resume: model_.screen = Screen::Game; model_.focused_field.clear(); break;
    case UiAction::Pause: open(Screen::Pause); break;
    case UiAction::Inventory: open(Screen::Inventory); break;
    case UiAction::CreativeInventory: open(Screen::CreativeInventory); break;
    case UiAction::Chat:
        open(Screen::Chat);
        model_.focused_field = "chat_input";
        break;
    case UiAction::PlayerList: open(Screen::PlayerList); break;
    case UiAction::Close: go_back(); break;
    case UiAction::Quit:
        if (!quit_armed_) {
            quit_armed_ = true;
            model_.status = "Press Quit again to exit";
        } else if (handler_) handler_(action, id);
        break;
    case UiAction::ConfirmQuit:
        if (handler_) handler_(action, id);
        break;
    case UiAction::SaveAndQuit:
        if (handler_) handler_(action, id);
        model_.screen = Screen::MainMenu;
        break;
    case UiAction::Reconnect:
        model_.join_progress = 0.0f;
        open(Screen::Loading);
        if (handler_) handler_(action, id);
        break;
    case UiAction::SendChat: send_chat(); break;
    case UiAction::ResetSettings: {
        const auto name = settings_.player_name;
        settings_ = Settings{};
        settings_.player_name = name;
        if (handler_) handler_(action, id);
        break;
    }
    case UiAction::SelectHotbar:
    case UiAction::InventorySlot:
    case UiAction::GiveItem:
    case UiAction::Craft:
    case UiAction::ToggleFlight:
    case UiAction::DropItem:
    case UiAction::TouchForward:
    case UiAction::TouchBack:
    case UiAction::TouchLeft:
    case UiAction::TouchRight:
    case UiAction::TouchJump:
    case UiAction::TouchSneak:
    case UiAction::TouchSprint:
    case UiAction::TouchAttack:
    case UiAction::TouchUse:
    case UiAction::TouchFlyUp:
    case UiAction::TouchFlyDown:
        if (handler_) handler_(action, id);
        break;
    case UiAction::ToggleFancy: apply_toggle("fancy_graphics"); break;
    case UiAction::ToggleLighting: apply_toggle("smooth_lighting"); break;
    case UiAction::ToggleClouds: apply_toggle("render_clouds"); break;
    case UiAction::ToggleVsync: apply_toggle("vsync"); break;
    case UiAction::ToggleTouch: apply_toggle("touch_controls"); break;
    case UiAction::ToggleAutoJump: apply_toggle("auto_jump"); break;
    case UiAction::ToggleFps: apply_toggle("show_fps"); break;
    case UiAction::None:
        break;
    }
}

std::vector<UiAction> UiManager::held_actions(const InputState& input) const {
    std::vector<UiAction> result;
    for (const auto& point : input.touches()) {
        if (!point.active) continue;
        for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
            if (!it->bounds.contains(point.x, point.y)) continue;
            const auto action = it->action;
            if ((action >= UiAction::TouchForward && action <= UiAction::TouchFlyDown) &&
                std::find(result.begin(), result.end(), action) == result.end()) result.push_back(action);
            break;
        }
    }
    return result;
}

bool UiManager::touch_over_ui(const InputState& input, std::uint32_t pointer_id) const {
    for (const auto& point : input.touches()) {
        if (point.id != pointer_id || !point.active) continue;
        for (auto it = hits_.rbegin(); it != hits_.rend(); ++it)
            if (it->bounds.contains(point.x, point.y)) return true;
        return false;
    }
    return false;
}

bool UiManager::handle_input(const InputState& input) {
    if (input.pressed(Key::Escape)) {
        if (model_.screen == Screen::Game) activate(UiAction::Pause);
        else if (model_.screen != Screen::MainMenu) activate(UiAction::Back);
        return true;
    }

    if (!model_.focused_field.empty()) {
        if (input.pressed(Key::Backspace)) {
            auto& field = model_.focused_field;
            std::string* target = nullptr;
            if (field == "server_name") target = &model_.server_name;
            else if (field == "server_address") target = &model_.server_address;
            else if (field == "server_port") target = &model_.server_port_input;
            else if (field == "world_name") target = &model_.world_name;
            else if (field == "world_seed") target = &model_.world_seed;
            else if (field == "chat_input") target = &model_.chat_draft;
            else if (field == "player_name") target = &settings_.player_name;
            if (target && !target->empty()) target->pop_back();
            return true;
        }
        if (input.pressed(Key::Enter)) {
            if (model_.focused_field == "chat_input") send_chat();
            else model_.focused_field.clear();
            return true;
        }
        if (!input.text().empty()) {
            append_text(input.text());
            return true;
        }
    }

    if (!input.mouse_down(0) && active_slider_pointer_ < 0) active_slider_.clear();
    for (const auto& point : input.touches()) {
        if (active_slider_pointer_ >= 0 && !point.active &&
            point.id == static_cast<std::uint32_t>(active_slider_pointer_)) {
            active_slider_.clear();
            active_slider_pointer_ = -1;
        }
    }
    bool touch_down = false;
    std::uint32_t touch_id = 0;
    for (const auto& point : input.touches()) {
        if (input.touch_pressed(point.id)) { touch_down = true; touch_id = point.id; break; }
    }
    if (input.mouse_pressed(0) || touch_down) {
        float x = input.mouse_x(), y = input.mouse_y();
        if (touch_down) {
            for (const auto& point : input.touches()) {
                if (input.touch_pressed(point.id)) { x = point.x; y = point.y; break; }
            }
        }
        if (const auto* hit = find_hit(x, y)) {
            if (hit->kind == HitKind::Slider) {
                active_slider_ = hit->id;
                active_slider_pointer_ = touch_down ? static_cast<int>(touch_id) : -1;
                set_slider(*hit, x, hit->bounds.width);
                return true;
            }
            if (hit->kind == HitKind::TextField) {
                model_.focused_field = hit->id;
                return true;
            }
            activate(hit->action, hit->id);
            return true;
        }
    }

    if (!active_slider_.empty() && active_slider_pointer_ >= 0) {
        for (const auto& point : input.touches()) {
            if (!point.active || point.id != static_cast<std::uint32_t>(active_slider_pointer_)) continue;
            for (const auto& hit : hits_) {
                if (hit.id == active_slider_ && hit.kind == HitKind::Slider) {
                    set_slider(hit, point.x, hit.bounds.width);
                    return true;
                }
            }
        }
    } else if (!active_slider_.empty() && input.mouse_down(0)) {
        for (const auto& hit : hits_) {
            if (hit.id == active_slider_ && hit.kind == HitKind::Slider) {
                set_slider(hit, input.mouse_x(), hit.bounds.width);
                return true;
            }
        }
    }
    return false;
}

void UiManager::render(RenderFrame& frame, const InputState& input, const UiView& view) {
    frame.ui.clear();
    const auto scale = interface_scale(frame.camera.width, frame.camera.height, settings_.gui_scale_percent);
    UiCanvas canvas(frame, input, scale);
    draw_screen(canvas, model_, settings_, view);
    hits_ = canvas.hits();
}

} // namespace obsidian::ui
