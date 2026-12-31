#pragma once
#include "ui/Resources.h"
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace obsidian::ui {

enum class Screen {
    Title, ServerList, DirectConnect, Settings, Loading,
    InGame, Pause, Inventory, Chat, Disconnected
};

enum class ActionType {
    None, Connect, Disconnect, Quit, SendChat, Resume,
    OpenInventory, CloseInventory, ChangeRenderDistance, ChangeName,
    AddServer, DeleteServer, ShowServerList, ShowDirectConnect, ShowSettings, ShowTitle, ToggleDebug, CycleSensitivity
};

struct UiAction {
    ActionType type = ActionType::None;
    std::string text;
    int value = 0;
};

struct ItemStackUi {
    std::string name;
    int count = 0;
    int iconTile = 0;
};

struct ChatLine {
    std::string text;
    uint32_t color = 0xffffffff;
    float age = 0;
};

class Ui {
public:
    explicit Ui(Resources& resources) : res_(resources) {}

    void draw(UiFrame& frame, float width, float height);
    UiAction pointer(float x, float y, bool down, int button = 0);
    UiAction key(int key, bool down, const std::string& text = {});
    void tick(float dt);

    Screen screen() const { return screen_; }
    void setScreen(Screen s) { screen_ = s; }
    void setLoading(const std::string& status, float progress = 0.0f);
    void setDisconnectReason(const std::string& reason);
    void pushChat(const std::string& text, uint32_t color = 0xffffffff);
    void showToast(const std::string& text);
    void setConnectTarget(const std::string& address, uint16_t port) { target_ = address; port_ = port; }

    struct Hud {
        float health = 20.0f, maxHealth = 20.0f;
        float food = 20.0f;
        float xp = 0;
        int selectedSlot = 0;
        std::array<ItemStackUi, 9> hotbar;
        std::array<ItemStackUi, 36> inventory;
        std::string positionText;
        std::string fpsText;
        std::string serverText;
    };
    Hud& hud() { return hud_; }
    const Hud& hud() const { return hud_; }
    std::vector<ChatLine>& chat() { return chat_; }
    const std::vector<ChatLine>& chat() const { return chat_; }
    const std::vector<ChatLine>& toasts() const { return toasts_; }
    const std::string& chatInput() const { return chatInput_; }
    const std::string& nameInput() const { return nameInput_; }
    const std::string& addressInput() const { return addressInput_; }

    // Virtual keyboard/touch text input support (Android).
    void appendText(const std::string& s);
    void backspace();

public:
    struct HitBox {
        float x0, y0, x1, y1;
        std::function<UiAction()> action;
    };
    void drawButton(UiFrame& f, float x, float y, float w, float h, const std::string& label,
                    std::function<UiAction()> actionFn = nullptr);
    void registerHit(float x, float y, float w, float h, std::function<UiAction()> fn);

private:
    Resources& res_;
    Screen screen_ = Screen::Title;
    Hud hud_;
    std::vector<HitBox> hits_;
    std::vector<ChatLine> chat_;
    std::vector<ChatLine> toasts_;
    float width_ = 1, height_ = 1;
    float time_ = 0;
    std::string loadingStatus_ = "Connecting...";
    float loadingProgress_ = 0;
    std::string disconnectReason_;
    std::string chatInput_;
    std::string nameInput_;
    std::string addressInput_;
    std::string target_;
    uint16_t port_ = 19132;
    bool mouseDown_ = false;
    bool chatOpen_ = false;
};

} // namespace obsidian::ui
