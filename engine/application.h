#pragma once

#include "audio/engine.h"
#include "chunks/stream.h"
#include "entities/entity.h"
#include "engine/input.h"
#include "engine/settings.h"
#include "gameplay/interaction.h"
#include "gameplay/player.h"
#include "inventory/inventory.h"
#include "meshing/mesh_manager.h"
#include "network/client.h"
#include "renderer/renderer.h"
#include "resources/pack.h"
#include "ui/manager.h"
#include "world/world.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace obsidian {

// Owns the native client systems. Platform frontends feed InputEvent values and call
// tick(); tests can use the same entry points without a window system.
class Application {
public:
    Application(int width = 854, int height = 480);
    ~Application();
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    bool initialize(int width, int height, void* native_window = nullptr);
    void shutdown();
    void tick(float delta_seconds);
    void handle(const InputEvent& event) { input_.handle(event); }
    void resize(int width, int height);
    bool save_screenshot(const std::filesystem::path& path) const;
    void request_quit() { running_ = false; }
    bool running() const { return running_; }
    bool initialized() const { return initialized_; }

    bool load_settings(const std::filesystem::path& path);
    bool save_settings(const std::filesystem::path& path) const;
    bool start_local_world(const WorldOptions& options);
    bool connect_server(const std::string& host, std::uint16_t port);
    void disconnect_server();
    void activate(ui::UiAction action, const std::string& id = {});

    ui::UiModel& ui_model() { return model_; }
    const ui::UiModel& ui_model() const { return model_; }
    InputState& input() { return input_; }
    World& world() { return world_; }
    Player& player() { return player_; }
    Inventory& inventory() { return inventory_; }
    EntityManager& entities() { return entities_; }
    network::Client& network() { return network_; }
    audio::Engine& audio() { return audio_; }
    resources::PackManager& packs() { return packs_; }
    const Renderer* renderer() const { return renderer_.get(); }
    const StreamStats& stream_stats() const { return stream_stats_; }
    const Settings& settings() const { return settings_; }
    Settings& settings() { return settings_; }
    float fps() const { return fps_; }

private:
    void on_ui_action(ui::UiAction action, const std::string& id);
    void update_loading(float delta_seconds);
    void update_gameplay(float delta_seconds);
    void update_touch(const std::vector<ui::UiAction>& held);
    void render_frame();
    void enter_game();
    void show_disconnect(const std::string& reason);
    bool play_sound(audio::Sound sound);

    Settings settings_;
    ui::UiModel model_;
    InputState input_;
    ui::UiManager ui_;
    World world_;
    ChunkStream stream_;
    MeshManager meshes_;
    Player player_;
    Inventory inventory_;
    EntityManager entities_;
    InteractionSystem interactions_;
    ItemUseSystem item_use_;
    network::Client network_;
    resources::PackManager packs_;
    audio::Engine audio_;
    std::unique_ptr<Renderer> renderer_;
    StreamStats stream_stats_;
    std::vector<ui::UiAction> touch_held_;
    std::chrono::steady_clock::time_point last_tick_{};
    float fps_ = 0.0f;
    float network_wait_ = 0.0f;
    int width_ = 854;
    int height_ = 480;
    bool initialized_ = false;
    bool running_ = true;
    bool local_loading_ = false;
    bool quit_requested_ = false;
};

} // namespace obsidian
