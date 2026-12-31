#include "game/GameClient.h"
#include "core/Log.h"
#include "net/Packets.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace obsidian::game {
namespace {

constexpr int kAuthPacketInterval = 4; // ticks (20 Hz -> 5 packets/s)
constexpr float kChunkScanInterval = 1.0f;

Vec3 forward(float yaw, float pitch) {
    float cp = std::cos(pitch);
    return {std::sin(yaw) * cp, std::sin(pitch), -std::cos(yaw) * cp};
}

int32_t clampInt(int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); }

} // namespace

bool GameClient::init(uint32_t width, uint32_t height, render::SurfaceKind kind, void* surfaceData) {
    width_ = width; height_ = height;
    uiRes_.loadDefaultFont("assets/fonts/DejaVuSans.ttf");
    uiRes_.buildAtlas();
    uiRes_.loadConfig("assets/obsidian_config.json");
    config_ = uiRes_.settings();

    // Seed a minimal block registry with common blocks so placement/break work offline.
    std::vector<net::BlockDefinition> seed;
    auto add = [&](const std::string& name, nbt::Value states = nbt::Value{}) {
        net::BlockDefinition def;
        def.name = name;
        def.states = std::move(states);
        seed.push_back(std::move(def));
    };
    add("minecraft:air");
    add("minecraft:stone");
    add("minecraft:dirt");
    add("minecraft:grass_block");
    add("minecraft:sand");
    add("minecraft:wood");
    add("minecraft:planks");
    add("minecraft:oak_log");
    add("minecraft:leaves");
    add("minecraft:water");
    add("minecraft:lava");
    add("minecraft:glass");
    add("minecraft:cobblestone");
    add("minecraft:bedrock");
    world::BlockRegistry reg;
    reg.initialize(seed);
    world_.setBlockRegistry(reg);

    pipeline_ = std::make_unique<world::ChunkPipeline>(world_, 4);
    pipeline_->setOnMesh([this](world::MeshResult&& r) { renderer_.uploadMesh(std::move(r)); });

    if (!renderer_.init(width, height, kind, surfaceData, world_, *pipeline_, uiRes_)) {
        Log::warn("renderer unavailable; continuing headless");
    }
    running_ = true;
    return true;
}

void GameClient::shutdown() {
    running_ = false;
    if (session_) {
        session_->disconnect();
        session_.reset();
    }
    pipeline_->clear();
    renderer_.clearMeshes();
    renderer_.waitIdle();
}

void GameClient::setSurface(uint32_t width, uint32_t height, render::SurfaceKind kind, void* surfaceData) {
    width_ = width; height_ = height;
    renderer_.resize(width, height);
}

bool GameClient::connect(const ServerConfig& cfg) {
    cfg_ = cfg;
    if (cfg_.username.empty()) cfg_.username = config_.username;
    net::LoginIdentity identity;
    identity.displayName = cfg_.username;
    identity.serverAddress = cfg_.host;
    identity.languageCode = "en_US";

    if (!session_) {
        session_ = std::make_unique<net::Session>();
    } else {
        session_->disconnect();
    }

    bool ok = session_->connect(cfg_.host, uint16_t(cfg_.port), identity,
                                [this](const net::Packet& p) { onServerPacket(p); },
                                [this](const std::string& reason) {
                                    if (ui_.screen() != ui::Screen::Disconnected)
                                        ui_.setDisconnectReason(reason);
                                    ui_.setScreen(ui::Screen::Disconnected);
                                    if (session_) session_->disconnect();
                                });
    if (!ok) {
        Log::error("Failed to connect to " + cfg_.host + ":" + std::to_string(cfg_.port));
        ui_.setDisconnectReason("Connection refused");
        ui_.setScreen(ui::Screen::Disconnected);
        return false;
    }
    ui_.setLoading("Connecting to " + cfg_.host, 0.0f);
    ui_.setScreen(ui::Screen::Loading);
    actions_.physics.position = {0, 72, 0};
    tick_ = 0;
    return true;
}

bool GameClient::disconnect() {
    if (session_) session_->disconnect();
    ui_.setScreen(ui::Screen::Disconnected);
    return true;
}

void GameClient::onServerPacket(const net::Packet& raw) {
    uint32_t id = uint32_t(raw.id());
    switch (net::PacketId(id)) {
    case net::PacketId::IDStartGame: {
        const auto* sg = dynamic_cast<const net::StartGame*>(&raw);
        if (sg) {
            actions_.physics.position = sg->playerPosition;
            Log::info("StartGame received: world=" + sg->worldId + " seed=" + std::to_string(sg->worldSeed));
            ui_.setScreen(ui::Screen::InGame);
            ui_.setLoading("", 1.0f);
        }
        break;
    }
    case net::PacketId::IDLevelChunk: {
        auto* lc = static_cast<const net::LevelChunk*>(&raw);
        pipeline_->enqueueChunk(lc->position.x, lc->position.z, 10,
                               world_.minSubChunkY(), lc->subChunkCount,
                               lc->blobHashes.empty() ? 0 : lc->blobHashes[0],
                               lc->payload);
        break;
    }
    case net::PacketId::IDSubChunk: {
        auto* sc = static_cast<const net::SubChunk*>(&raw);
        for (const auto& e : sc->entries) {
            if (e.result != 1 && e.result != 6) continue;
            pipeline_->enqueueChunk(sc->position.x, sc->position.z, 10,
                                   world_.minSubChunkY(), 1,
                                   e.blobHashPresent ? e.blobHash : 0, e.payload);
        }
        break;
    }
    case net::PacketId::IDSetHealth: {
        ui_.hud().health = float(static_cast<const net::SetHealth*>(&raw)->health);
        ui_.hud().maxHealth = ui_.hud().health;
        break;
    }
    case net::PacketId::IDSetTime: {
        (void)static_cast<const net::SetTime*>(&raw)->time;
        break;
    }
    case net::PacketId::IDText: {
        handleText(*static_cast<const net::Text*>(&raw));
        break;
    }
    case net::PacketId::IDTransfer: {
        auto* t = static_cast<const net::Transfer*>(&raw);
        Log::info("Server transfer to " + t->address + ":" + std::to_string(t->port));
        session_->disconnect();
        connect({cfg_.host, t->port, cfg_.username});
        break;
    }
    case net::PacketId::IDMovePlayer: {
        auto* m = static_cast<const net::MovePlayer*>(&raw);
        // Server authoritative: accept position on divergence beyond tolerance.
        float d = std::abs(m->position.x - actions_.physics.position.x) +
                  std::abs(m->position.y - actions_.physics.position.y) +
                  std::abs(m->position.z - actions_.physics.position.z);
        if (d > 2.5f) actions_.physics.position = m->position;
        break;
    }
    default:
        break; // Ignore unhandled packets
    }
}

void GameClient::handleText(const net::Text& t) {
    if (t.type == 0 || t.type == 2) {
        ui_.pushChat(t.message, 0xffffffff);
    }
}

void GameClient::onKey(int key, int action) {
    bool down = action != 0;
    ui::UiAction ua = ui_.key(key, down, "");
    if (ua.type == ui::ActionType::None) return;
    switch (ua.type) {
    case ui::ActionType::Quit:
        running_ = false;
        break;
    case ui::ActionType::Disconnect:
        disconnect();
        break;
    case ui::ActionType::Resume:
        ui_.setScreen(ui::Screen::InGame);
        break;
    case ui::ActionType::OpenInventory:
        ui_.setScreen(ui::Screen::Inventory);
        break;
    case ui::ActionType::CloseInventory:
        ui_.setScreen(ui::Screen::InGame);
        break;
    case ui::ActionType::ToggleDebug:
        config_.showDebug = !config_.showDebug;
        uiRes_.settings() = config_;
        break;
    case ui::ActionType::SendChat:
        if (session_ && connected() && !ui_.chatInput().empty()) {
            net::Text msg;
            msg.type = 0;
            msg.message = ui_.chatInput();
            session_->send(msg);
            ui_.pushChat("[You] " + ui_.chatInput(), 0x88aaffff);
        }
        break;
    default:
        break;
    }

    if (!connected()) return;
    // Game keys
    auto& p = actions_.physics;
    bool fwd = down && key == 0x57;   // W
    bool back = down && key == 0x53;  // S
    bool left = down && key == 0x41;  // A
    bool right = down && key == 0x44; // D
    bool jump = down && key == 0x5a;  // Z / Space
    bool sneak = down && key == 0x53; // S also sneak
    bool sprint = down && key == 0x58; // X
    bool flyToggle = down && key == 0x46; // F

    actions_.physics.moveInput = {(right ? 1.0f : 0) - (left ? 1.0f : 0),
                          (fwd ? 1.0f : 0) - (back ? 1.0f : 0)};
    p.sneaking = sneak;
    p.sprinting = sprint;
    p.jumping = jump;
    if (flyToggle) p.flying = !p.flying;
    if (down && key == 0x44) { /* skip */ }
    if (down && key == 0x20) { /* space = jump */ }
    (void)fwd; (void)back; (void)left;
}

void GameClient::onTextInput(const std::string& text) {
    ui_.appendText(text);
}

void GameClient::onMouseButton(int button, bool down, float x, float y) {
    ui::UiAction ua = ui_.pointer(x, y, down, button);
    if (ua.type != ui::ActionType::None) {
        switch (ua.type) {
        case ui::ActionType::Connect:
            connect({cfg_.host, uint16_t(cfg_.port), cfg_.username});
            break;
        case ui::ActionType::Disconnect:
            disconnect();
            break;
        case ui::ActionType::Quit:
            running_ = false;
            break;
        case ui::ActionType::ShowTitle:
            ui_.setScreen(ui::Screen::Title);
            break;
        case ui::ActionType::ShowServerList:
            ui_.setScreen(ui::Screen::ServerList);
            break;
        case ui::ActionType::ShowDirectConnect:
            ui_.setScreen(ui::Screen::DirectConnect);
            break;
        case ui::ActionType::ShowSettings:
            ui_.setScreen(ui::Screen::Settings);
            break;
        case ui::ActionType::OpenInventory:
            ui_.setScreen(ui::Screen::Inventory);
            break;
        case ui::ActionType::CloseInventory:
            ui_.setScreen(ui::Screen::InGame);
            break;
        case ui::ActionType::Resume:
            ui_.setScreen(ui::Screen::InGame);
            break;
        case ui::ActionType::ChangeRenderDistance:
            config_.renderDistance = clampInt(config_.renderDistance + 1, 2, 32);
            uiRes_.settings() = config_;
            break;
        case ui::ActionType::AddServer:
            config_.username = ui_.nameInput();
            break;
        case ui::ActionType::DeleteServer:
            break;
        default:
            break;
        }
        return;
    }
    if (!connected() || ui_.screen() != ui::Screen::InGame) return;
    if (down) {
        // Left click: break or attack; right click: place.
        if (button == 0) actions_.attacking = true;
        if (button == 2) {
            Vec3 dir = forward(actions_.physics.yaw, actions_.physics.pitch);
            BlockTarget tgt = Interaction::raycast(world_, actions_.physics.position + Vec3(0, 1.62f, 0), dir, 5.5f);
            if (tgt.valid) Interaction::blockPlace(world_, tgt, 1);
        }
    } else {
        actions_.attacking = false;
        if (button == 0 && actions_.breakActive) actions_.breakActive = false;
    }
}

void GameClient::onMouseMove(float x, float y) {
    if (!connected() || ui_.screen() != ui::Screen::InGame) return;
    float sens = config_.sensitivity * 0.0024f;
    actions_.physics.yaw -= x * sens;
    actions_.physics.pitch = std::clamp(actions_.physics.pitch + y * sens, -1.55f, 1.55f);
}

void GameClient::onPointerDown(float x, float y) { onMouseButton(0, true, x, y); }
void GameClient::onPointerUp(float x, float y) { onMouseButton(0, false, x, y); }
void GameClient::onPointerMove(float x, float y) { onMouseMove(x, y); }

void GameClient::sendAuthInput() {
    if (!session_) return;
    net::PlayerAuthInput p;
    p.pitch = actions_.physics.pitch;
    p.yaw = actions_.physics.yaw;
    p.position = actions_.physics.position;
    p.moveVector = actions_.physics.moveInput;
    p.inputFlags.clear();
    if (actions_.physics.sprinting) p.inputFlags.push_back(int32_t(net::InputFlag::Sprinting));
    if (actions_.physics.sneaking) p.inputFlags.push_back(int32_t(net::InputFlag::Sneaking));
    if (actions_.physics.jumping) p.inputFlags.push_back(int32_t(net::InputFlag::Jumping));
    p.inputMode = 1;
    p.playMode = 0;
    p.interactionModel = 0;
    p.interactPitch = actions_.physics.pitch;
    p.interactYaw = actions_.physics.yaw;
    p.tick = uint64_t(tick_);
    p.delta = Vec3{0, 0, 0};
    session_->send(p);
}

void GameClient::updateChunks(float dt) {
    static float accum = 0;
    accum += dt;
    if (accum < kChunkScanInterval) return;
    accum = 0;
    int r = config_.renderDistance;
    for (int dx = -r; dx <= r; ++dx) {
        for (int dz = -r; dz <= r; ++dz) {
            int32_t x = int32_t(std::floor(actions_.physics.position.x / 16.0f)) + dx;
            int32_t z = int32_t(std::floor(actions_.physics.position.z / 16.0f)) + dz;
            pipeline_->enqueueChunk(x, z, 50, world_.minSubChunkY(), 0, 0, {});
        }
    }
    // Evict distant chunks to bound memory.
    int32_t px = int32_t(std::floor(actions_.physics.position.x / 16.0f));
    int32_t pz = int32_t(std::floor(actions_.physics.position.z / 16.0f));
    int32_t keepR = r + 2;
    for (auto [cx, cz] : world_.chunkCoords()) {
        int32_t dist = std::max(std::abs(cx - px), std::abs(cz - pz));
        if (dist > keepR) {
            renderer_.removeMesh(cx, cz);
            world_.removeChunk(cx, cz);
        }
    }
}

void GameClient::update(float dt) {
    if (!running_) return;
    ++tick_;
    ui_.tick(dt);

    if (session_) {
        session_->poll(1);
        pipeline_->drainCompleted();
    }

    if (ui_.screen() == ui::Screen::InGame) {
        Physics::step(actions_.physics, world_, dt);
        Interaction::updateBreak(actions_, world_, tick_, dt);
        if (actions_.attacking) {
            Vec3 dir = forward(actions_.physics.yaw, actions_.physics.pitch);
            BlockTarget tgt = Interaction::raycast(world_, actions_.physics.position + Vec3(0, 1.62f, 0), dir, 5.5f);
            if (tgt.valid) Interaction::blockBreak(world_, tgt);
            actions_.attacking = false;
        }
        updateChunks(dt);
        if (tick_ % kAuthPacketInterval == 0) sendAuthInput();
    }

    // HUD
    auto& hud = ui_.hud();
    hud.selectedSlot = actions_.selectedSlot;
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.0f %.0f %.0f", actions_.physics.position.x,
                  actions_.physics.position.y, actions_.physics.position.z);
    hud.positionText = buf;
    std::snprintf(buf, sizeof(buf), "%.0f fps", dt > 0 ? 1.0f / dt : 0.0f);
    hud.fpsText = buf;
    hud.serverText = connected() ? cfg_.host : std::string("—");
}

void GameClient::render() {
    camera_.position = actions_.physics.position;
    camera_.yaw = actions_.physics.yaw;
    camera_.pitch = actions_.physics.pitch;
    camera_.fov = config_.fov;
    renderer_.setCamera(camera_);

    ui::UiFrame uiFrame;
    ui_.draw(uiFrame, float(width_), float(height_));
    renderer_.render(uiFrame);
}

} // namespace obsidian::game
