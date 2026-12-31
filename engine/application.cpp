#include "engine/application.h"

#include "renderer/software_renderer.h"

#include <algorithm>
#include <cstdlib>
#include <cmath>

namespace obsidian {
namespace {

std::uint16_t parse_port(const std::string& text, std::uint16_t fallback = 19132) {
    if (text.empty()) return fallback;
    char* end = nullptr;
    const auto value = std::strtoul(text.c_str(), &end, 10);
    if (!end || *end != '\0' || value == 0 || value > 65535) return 0;
    return static_cast<std::uint16_t>(value);
}

bool has_action(const std::vector<ui::UiAction>& actions, ui::UiAction action) {
    return std::find(actions.begin(), actions.end(), action) != actions.end();
}

} // namespace

Application::Application(int width, int height)
    : ui_(settings_, model_), stream_(world_, TerrainGenerator(world_.options()), 2),
      last_tick_(std::chrono::steady_clock::now()), width_(std::max(1, width)), height_(std::max(1, height)) {
    ui_.set_action_handler([this](ui::UiAction action, const std::string& id) { on_ui_action(action, id); });
    audio_.initialize();
}

Application::~Application() { shutdown(); }

bool Application::initialize(int width, int height, void* native_window) {
    width_ = std::max(1, width);
    height_ = std::max(1, height);
    RendererKind kind = RendererKind::Automatic;
    if (settings_.graphics_api == GraphicsApi::Vulkan) kind = RendererKind::Vulkan;
    else if (settings_.graphics_api == GraphicsApi::Software) kind = RendererKind::Software;
    renderer_ = create_renderer(kind);
    if (!renderer_ || !renderer_->initialize(width_, height_, native_window)) {
        renderer_ = std::make_unique<SoftwareRenderer>();
        if (!renderer_->initialize(width_, height_, native_window)) return false;
    }
    initialized_ = true;
    running_ = true;
    last_tick_ = std::chrono::steady_clock::now();
    return true;
}

void Application::shutdown() {
    stream_.stop();
    network_.disconnect();
    audio_.shutdown();
    if (renderer_) renderer_->shutdown();
    initialized_ = false;
}

bool Application::load_settings(const std::filesystem::path& path) {
    if (!settings_.load(path)) return false;
    audio_.set_volumes(settings_.master_volume, settings_.music_volume, settings_.sound_volume);
    return true;
}

bool Application::save_settings(const std::filesystem::path& path) const {
    return settings_.save(path);
}

void Application::resize(int width, int height) {
    width_ = std::max(1, width);
    height_ = std::max(1, height);
    if (renderer_) renderer_->resize(width_, height_);
}

bool Application::save_screenshot(const std::filesystem::path& path) const {
    return renderer_ && renderer_->save_png(path);
}

bool Application::start_local_world(const WorldOptions& options) {
    stream_.stop();
    network_.disconnect();
    world_.clear();
    world_.set_options(options);
    stream_.set_generator(TerrainGenerator(options));
    meshes_.clear();
    const ChunkKey center{options.dimension, 0, 0};
    world_.ensure_chunk(center);
    const TerrainGenerator generator(options);
    int spawn_height = generator.height(8, 8);
    for (int x = 0; x < 16; ++x)
        for (int z = 0; z < 16; ++z) spawn_height = std::max(spawn_height, generator.height(x, z));
    // Start above the local canopy; gravity then settles the player onto the terrain.
    player_.respawn({8.5f, static_cast<float>(spawn_height + 8), 8.5f});
    player_.look(0.0f, -140.0f, 1.0f);
    player_.set_game_mode(GameMode::Survival);
    stream_.set_view(player_.position(), settings_.render_distance);
    stream_.start();
    stream_.poll();
    local_loading_ = false;
    network_wait_ = 0.0f;
    model_.screen = ui::Screen::Game;
    model_.previous_screen = ui::Screen::MainMenu;
    model_.join_progress = 1.0f;
    model_.status = "World ready: " + options.name;
    model_.disconnect_reason.clear();
    model_.chat_lines.clear();
    model_.player_list = {settings_.player_name};
    return true;
}

bool Application::connect_server(const std::string& host, std::uint16_t port) {
    if (host.empty() || port == 0) {
        show_disconnect("Enter a valid server address and UDP port");
        return false;
    }
    stream_.stop();
    local_loading_ = false;
    network_wait_ = 0.0f;
    model_.status = "Connecting to " + host + ":" + std::to_string(port);
    model_.screen = ui::Screen::Loading;
    if (!network_.connect(host, port)) {
        show_disconnect(network_.last_error().empty() ? "Could not connect to server" : network_.last_error());
        return false;
    }
    return true;
}

void Application::disconnect_server() {
    network_.disconnect();
    if (model_.screen == ui::Screen::Game || model_.screen == ui::Screen::Loading ||
        model_.screen == ui::Screen::Disconnect) model_.screen = ui::Screen::MainMenu;
}

void Application::show_disconnect(const std::string& reason) {
    model_.disconnect_reason = reason;
    model_.status = reason;
    model_.screen = ui::Screen::Disconnect;
    local_loading_ = false;
}

void Application::enter_game() {
    model_.screen = ui::Screen::Game;
    model_.join_progress = 1.0f;
    model_.status = network_.connected() ? "Connected to " + network_.server_name() : "World ready";
}

void Application::update_loading(float delta_seconds) {
    if (local_loading_) {
        stream_.poll();
        stream_stats_ = stream_.stats();
        const auto target = std::max<std::size_t>(1, static_cast<std::size_t>(settings_.render_distance) * 4);
        model_.join_progress = std::clamp(static_cast<float>(world_.chunk_count()) / target, 0.0f, 0.95f);
        model_.status = "Loading chunks " + std::to_string(world_.chunk_count()) + "/" + std::to_string(target);
        return;
    }
    if (network_.state() == network::ConnectionState::Connected) {
        enter_game();
        return;
    }
    if (network_.state() == network::ConnectionState::Failed) {
        show_disconnect(network_.last_error());
        return;
    }
    network_wait_ += delta_seconds;
    switch (network_.state()) {
    case network::ConnectionState::Connecting:
        model_.status = "Pinging " + model_.server_address;
        break;
    case network::ConnectionState::Discovering:
    case network::ConnectionState::Negotiating:
        model_.status = "Negotiating RakNet session with " + network_.server_name();
        break;
    case network::ConnectionState::AwaitingLogin:
        model_.status = "RakNet connected; Bedrock identity login is not implemented";
        if (network_wait_ > 5.0f)
            show_disconnect("Server negotiation succeeded, but Bedrock authentication is not implemented");
        break;
    default:
        break;
    }
}

void Application::update_touch(const std::vector<ui::UiAction>& held) {
    touch_held_ = held;
}

void Application::update_gameplay(float delta_seconds) {
    if (input_.pressed(Key::E)) { activate(ui::UiAction::Inventory); return; }
    if (input_.pressed(Key::T)) { activate(ui::UiAction::Chat); return; }
    if (input_.pressed(Key::F3)) { player_.toggle_flight(); return; }
    for (int i = 0; i < 9; ++i)
        if (input_.pressed(static_cast<Key>(static_cast<std::uint16_t>(Key::Num1) + i))) inventory_.select_slot(i);

    const auto held = ui_.held_actions(input_);
    update_touch(held);
    MovementInput movement;
    movement.forward = (input_.down(Key::W) ? 1.0f : 0.0f) - (input_.down(Key::S) ? 1.0f : 0.0f);
    movement.right = (input_.down(Key::D) ? 1.0f : 0.0f) - (input_.down(Key::A) ? 1.0f : 0.0f);
    movement.jump = input_.down(Key::Space);
    movement.sprint = input_.down(Key::LeftControl) || input_.down(Key::RightControl);
    movement.sneak = input_.down(Key::LeftShift) || input_.down(Key::RightShift);
    movement.fly_up = movement.jump;
    movement.fly_down = movement.sneak;
    if (has_action(held, ui::UiAction::TouchForward)) movement.forward += 1.0f;
    if (has_action(held, ui::UiAction::TouchBack)) movement.forward -= 1.0f;
    if (has_action(held, ui::UiAction::TouchRight)) movement.right += 1.0f;
    if (has_action(held, ui::UiAction::TouchLeft)) movement.right -= 1.0f;
    if (has_action(held, ui::UiAction::TouchJump) || has_action(held, ui::UiAction::TouchFlyUp)) movement.jump = movement.fly_up = true;
    if (has_action(held, ui::UiAction::TouchSneak) || has_action(held, ui::UiAction::TouchFlyDown)) movement.sneak = movement.fly_down = true;
    if (has_action(held, ui::UiAction::TouchSprint)) movement.sprint = true;
    movement.forward = std::clamp(movement.forward, -1.0f, 1.0f);
    movement.right = std::clamp(movement.right, -1.0f, 1.0f);

    if (input_.mouse_down(1) || input_.mouse_down(0)) {
        player_.look(input_.mouse_dx(), input_.mouse_dy(), settings_.mouse_sensitivity, settings_.invert_y);
    }
    for (const auto& point : input_.touches()) {
        if (!point.active || ui_.touch_over_ui(input_, point.id)) continue;
        player_.look(input_.touch_dx(point.id), input_.touch_dy(point.id), settings_.touch_sensitivity, settings_.invert_y);
    }
    player_.update(delta_seconds, movement, world_);
    interactions_.update(delta_seconds);
    item_use_.update(delta_seconds);
    entities_.update(delta_seconds);

    const auto target = interactions_.targeted_block(world_, player_);
    if (input_.mouse_down(0) && target.hit) {
        if (interactions_.mine(world_, inventory_, player_, target, delta_seconds)) play_sound(audio::Sound::Dig);
    }
    if (input_.mouse_pressed(1) && target.hit) {
        if (interactions_.place(world_, inventory_, player_, target)) play_sound(audio::Sound::Place);
    }
    if (input_.pressed(Key::F) && interactions_.attack(entities_, player_)) play_sound(audio::Sound::Hit);
    if (input_.pressed(Key::R) && item_use_.use(inventory_, player_, inventory_.selected_slot())) play_sound(audio::Sound::Click);
    if (input_.pressed(Key::Q)) {
        auto& held_stack = inventory_.slot(static_cast<std::size_t>(inventory_.selected_slot()));
        if (!held_stack.empty()) {
            entities_.spawn(EntityKind::Item, player_.eye_position(), "Dropped item");
            if (--held_stack.count <= 0) held_stack = {};
        }
    }
    if (player_.health() <= 0.0f) {
        player_.respawn();
        model_.status = "You died and respawned";
    }
}

bool Application::play_sound(audio::Sound sound) {
    audio_.play(sound);
    return true;
}

void Application::on_ui_action(ui::UiAction action, const std::string& id) {
    switch (action) {
    case ui::UiAction::None:
        if (id == "settings_changed") {
            settings_.clamp();
            audio_.set_volumes(settings_.master_volume, settings_.music_volume, settings_.sound_volume);
        }
        break;
    case ui::UiAction::JoinWorld: {
        WorldOptions options;
        if (id == "create_world") {
            options.name = model_.world_name.empty() ? "Obsidian World" : model_.world_name;
            options.seed = std::strtoull(model_.world_seed.c_str(), nullptr, 10);
        } else {
            const auto index = static_cast<std::size_t>(std::strtoul(id.c_str(), nullptr, 10));
            if (index < model_.worlds.size()) {
                options.name = model_.worlds[index].name;
                options.seed = std::strtoull(model_.worlds[index].seed.c_str(), nullptr, 10);
            }
        }
        start_local_world(options);
        break;
    }
    case ui::UiAction::Reconnect: {
        const auto port = parse_port(model_.server_port_input, model_.server_port);
        if (port != 0) connect_server(model_.server_address, port);
        break;
    }
    case ui::UiAction::JoinServer: {
        const auto port = parse_port(model_.server_port_input, model_.server_port);
        if (port == 0) { show_disconnect("Server port must be between 1 and 65535"); break; }
        model_.server_port = port;
        connect_server(model_.server_address, port);
        break;
    }
    case ui::UiAction::SaveServer:
        settings_.last_server = model_.server_address + ":" + std::to_string(model_.server_port);
        model_.status = "Server saved locally";
        break;
    case ui::UiAction::SendChat:
        if (!network_.connected()) model_.status = "Chat message kept locally; server login is incomplete";
        break;
    case ui::UiAction::CreativeInventory:
        player_.set_game_mode(GameMode::Creative);
        break;
    case ui::UiAction::SelectHotbar: {
        const auto slot = std::strtol(id.c_str(), nullptr, 10);
        if (slot >= 0 && slot < 9) inventory_.select_slot(static_cast<int>(slot));
        break;
    }
    case ui::UiAction::InventorySlot: {
        const auto slot = std::strtol(id.c_str(), nullptr, 10);
        if (slot >= 0 && slot < static_cast<int>(Inventory::kSlots)) {
            if (inventory_.selected_slot() < 9 && slot != inventory_.selected_slot())
                inventory_.move_slot(static_cast<std::size_t>(inventory_.selected_slot()), static_cast<std::size_t>(slot));
            else if (slot < 9) inventory_.select_slot(slot);
        }
        break;
    }
    case ui::UiAction::GiveItem: {
        const auto item = static_cast<std::uint32_t>(std::strtoul(id.c_str(), nullptr, 10));
        if (item != 0 && player_.game_mode() == GameMode::Creative) inventory_.add_item(item, 64);
        break;
    }
    case ui::UiAction::Craft: {
        Crafting crafting;
        const auto& recipes = Crafting::recipes();
        for (std::size_t i = 0; i < recipes.size(); ++i) {
            Inventory result = inventory_;
            if (crafting.craft(inventory_, result, i)) {
                inventory_ = std::move(result);
                model_.status = std::string("Crafted ") + recipes[i].name;
                play_sound(audio::Sound::Click);
                break;
            }
        }
        break;
    }
    case ui::UiAction::ToggleFlight: player_.toggle_flight(); break;
    case ui::UiAction::DropItem: {
        auto& stack = inventory_.slot(static_cast<std::size_t>(inventory_.selected_slot()));
        if (!stack.empty()) {
            entities_.spawn(EntityKind::Item, player_.eye_position(), "Dropped item");
            if (--stack.count <= 0) stack = {};
        }
        break;
    }
    case ui::UiAction::TouchAttack:
        if (interactions_.attack(entities_, player_)) play_sound(audio::Sound::Hit);
        break;
    case ui::UiAction::TouchUse:
        if (item_use_.use(inventory_, player_, inventory_.selected_slot())) play_sound(audio::Sound::Click);
        break;
    case ui::UiAction::SaveAndQuit:
        stream_.stop();
        network_.disconnect();
        model_.screen = ui::Screen::MainMenu;
        model_.status = "World session saved in memory";
        break;
    case ui::UiAction::Quit:
    case ui::UiAction::ConfirmQuit:
        running_ = false;
        quit_requested_ = true;
        break;
    case ui::UiAction::ResetSettings:
        audio_.set_volumes(settings_.master_volume, settings_.music_volume, settings_.sound_volume);
        break;
    case ui::UiAction::RealmStatus:
        model_.status = "Realms require Microsoft account authentication and are not implemented";
        break;
    case ui::UiAction::LANStatus:
        model_.status = "LAN discovery is not implemented";
        break;
    case ui::UiAction::ImportWorld:
        model_.status = "Load a resource pack through the Android storage picker when available";
        break;
    case ui::UiAction::ToggleFancy: settings_.fancy_graphics = !settings_.fancy_graphics; break;
    case ui::UiAction::ToggleLighting: settings_.smooth_lighting = !settings_.smooth_lighting; break;
    case ui::UiAction::ToggleClouds: settings_.render_clouds = !settings_.render_clouds; break;
    case ui::UiAction::ToggleVsync: settings_.vsync = !settings_.vsync; break;
    case ui::UiAction::ToggleTouch: settings_.touch_controls = !settings_.touch_controls; break;
    case ui::UiAction::ToggleAutoJump: settings_.auto_jump = !settings_.auto_jump; break;
    case ui::UiAction::ToggleFps: settings_.show_fps = !settings_.show_fps; break;
    default: break;
    }
}

void Application::activate(ui::UiAction action, const std::string& id) { ui_.activate(action, id); }

void Application::tick(float delta_seconds) {
    if (!initialized_ || !running_) return;
    const auto now = std::chrono::steady_clock::now();
    if (delta_seconds <= 0.0f) delta_seconds = std::chrono::duration<float>(now - last_tick_).count();
    delta_seconds = std::clamp(delta_seconds, 0.0f, 0.1f);
    if (delta_seconds > 0.0f) fps_ = 0.9f * fps_ + 0.1f / delta_seconds;
    last_tick_ = now;

    network_.update(delta_seconds);
    if (network_.state() == network::ConnectionState::Failed &&
        (model_.screen == ui::Screen::Loading || model_.screen == ui::Screen::Game))
        show_disconnect(network_.last_error());

    ui_.handle_input(input_);
    if (model_.screen == ui::Screen::Loading) update_loading(delta_seconds);
    if (model_.screen == ui::Screen::Game) update_gameplay(delta_seconds);

    if (stream_.running()) {
        stream_.set_view(player_.position(), settings_.render_distance);
        stream_.poll();
        stream_stats_ = stream_.stats();
    }
    audio_.set_volumes(settings_.master_volume, settings_.music_volume, settings_.sound_volume);
    std::vector<std::int16_t> audio_frames;
    audio_.render(audio_frames);
    render_frame();
    input_.end_frame();
}

void Application::render_frame() {
    if (!renderer_) return;
    Camera camera;
    camera.position = player_.eye_position();
    camera.yaw = player_.yaw();
    camera.pitch = player_.pitch();
    camera.field_of_view = settings_.field_of_view;
    camera.width = width_;
    camera.height = height_;
    meshes_.update(world_, camera, settings_.render_distance, true, settings_.fancy_graphics);
    RenderFrame frame;
    frame.camera = camera;
    frame.meshes = meshes_.visible_meshes();
    ui::UiView view;
    view.player = &player_;
    view.inventory = &inventory_;
    view.stats = &renderer_->stats();
    view.stream = &stream_stats_;
    view.connected = network_.connected();
    view.fps = fps_;
    ui_.render(frame, input_, view);
    renderer_->render(frame);
}

} // namespace obsidian
