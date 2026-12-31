#pragma once
#include "net/Session.h"
#include "world/World.h"
#include "render/Renderer.h"
#include "render/VulkanDevice.h"
#include "render/Atlas.h"
#include "ui/Resources.h"
#include "ui/Ui.h"
#include "game/Physics.h"
#include "game/Interaction.h"
#include "core/Log.h"
#include <atomic>
#include <functional>
#include <memory>
#include <string>

namespace obsidian::game {

struct ServerConfig {
    std::string host = "127.0.0.1";
    int port = 19132;
    std::string username = "Player";
};

class GameClient {
public:
    GameClient() : ui_(uiRes_) {}

    bool init(uint32_t width, uint32_t height, render::SurfaceKind kind, void* surfaceData);
    void shutdown();
    void setSurface(uint32_t width, uint32_t height, render::SurfaceKind kind, void* surfaceData);

    bool connect(const ServerConfig& cfg);
    bool disconnect();
    bool connected() const { return session_ && session_->connected(); }
    const net::Session& session() const { return *session_; }

    // UI input
    void onKey(int key, int action);
    void onTextInput(const std::string& text);
    void onMouseButton(int button, bool down, float x, float y);
    void onMouseMove(float x, float y);
    void onPointerDown(float x, float y);
    void onPointerUp(float x, float y);
    void onPointerMove(float x, float y);

    // Main tick
    void update(float dt);
    void render();

    PlayerActions& actions() { return actions_; }
    const PlayerActions& actions() const { return actions_; }
    render::Renderer& renderer() { return renderer_; }
    ui::Ui& ui() { return ui_; }
    world::World& world() { return world_; }

    bool headless() const { return !renderer_.available(); }
    bool running() const { return running_; }

private:
    void onServerPacket(const net::Packet& raw);
    void sendAuthInput();
    void handleText(const net::Text& t);
    void updateChunks(float dt);

    std::unique_ptr<net::Session> session_;
    world::World world_;
    std::unique_ptr<world::ChunkPipeline> pipeline_;
    render::Renderer renderer_;
    ui::Resources uiRes_;
    ui::Ui ui_;
    ui::Settings config_;
    PlayerActions actions_;
    ServerConfig cfg_;
    render::Camera camera_;
    bool running_ = false;
    int tick_ = 0;
    float lastUiClick_ = 0;
    uint32_t width_ = 1280, height_ = 720;
};

} // namespace obsidian::game
