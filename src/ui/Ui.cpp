#include "ui/Ui.h"
#include "ui/Font.h"
#include "ui/Screens.h"

#include <algorithm>

namespace obsidian::ui {

using Key = int;
enum Keys { kEscape = 27, kEnter = 13, kBackspace = 8, kTab = 9 };

void Ui::drawButton(UiFrame& f, float x, float y, float w, float h, const std::string& label,
                    std::function<UiAction()> fn) {
    Resources::Rect uv = res_.widget(mouseDown_ ? Resources::kButtonHover : Resources::kButton);
    pushQuad(f, uv, x, y, w, h, 255, 255, 255, 240, width_, height_);
    float tw = res_.measureText(label, 0.85f * res_.settings().guiScale);
    pushText(f, res_, label, x + (w - tw) * 0.5f, y + h * 0.5f - 14 * res_.settings().guiScale,
             0.85f * res_.settings().guiScale, 0xffffffff, width_, height_, true);
    if (fn) registerHit(x, y, w, h, std::move(fn));
}

void Ui::registerHit(float x, float y, float w, float h, std::function<UiAction()> fn) {
    hits_.push_back({x, y, x + w, y + h, std::move(fn)});
}

void Ui::draw(UiFrame& frame, float width, float height) {
    width_ = width; height_ = height;
    hits_.clear();
    frame.clear();
    float s = res_.settings().guiScale * std::max(0.6f, std::min(width / 1280.0f, height / 720.0f));
    ScreenContext ctx{frame, res_, *this, width, height, s};
    float cx = width * 0.5f;

    switch (screen_) {
    case Screen::Title: {
        // Panorama-style gradient background (procedural, no proprietary assets).
        Resources::Rect white = res_.widget(Resources::kWhite);
        for (int i = 0; i < 16; ++i) {
            float t = float(i) / 16.0f;
            uint8_t r = uint8_t(24 + t * 34), g = uint8_t(44 + t * 52), b = uint8_t(72 + t * 48);
            pushQuad(frame, white, 0, height * t, width, height / 16.0f + 1, r, g, b, 255, width, height);
        }
        pushText(frame, res_, "O B S I D I A N", cx - res_.measureText("O B S I D I A N", 2.6f * s) * 0.5f,
                 height * 0.16f, 2.6f * s, 0xfff0f4ff, width, height, true);
        pushText(frame, res_, "Native Bedrock Client  •  Protocol 2259",
                 cx - res_.measureText("Native Bedrock Client  •  Protocol 2259", 0.75f * s) * 0.5f,
                 height * 0.27f, 0.75f * s, 0xffc0d8ff, width, height, false);
        float bw = 300 * s, bh = 44 * s, by = height * 0.40f;
        drawButton(frame, cx - bw * 0.5f, by, bw, bh, "Play / Servers", [] {
            UiAction a; a.type = ActionType::ShowServerList; return a;
        });
        drawButton(frame, cx - bw * 0.5f, by + 56 * s, bw, bh, "Direct Connect", [] {
            UiAction a; a.type = ActionType::ShowDirectConnect; return a;
        });
        drawButton(frame, cx - bw * 0.5f, by + 112 * s, bw, bh, "Options...", [] {
            UiAction a; a.type = ActionType::ShowSettings; return a;
        });
        drawButton(frame, cx - bw * 0.5f, by + 168 * s, bw, bh, "Quit Game", [] {
            UiAction a; a.type = ActionType::Quit; return a;
        });
        pushText(frame, res_, "Player: " + res_.settings().username, 16 * s, height - 36 * s, 0.7f * s, 0xffcccccc, width, height);
        break;
    }
    case Screen::ServerList: {
        Resources::Rect white = res_.widget(Resources::kWhite);
        pushQuad(frame, white, 0, 0, width, height, 28, 42, 62, 255, width, height);
        pushText(frame, res_, "Select Server", cx - res_.measureText("Select Server", 1.3f * s) * 0.5f,
                 26 * s, 1.3f * s, 0xffffffff, width, height);
        float bw = 260 * s, bh = 40 * s;
        float listY = 90 * s;
        auto& servers = res_.servers();
        if (servers.empty()) {
            pushText(frame, res_, "No saved servers. Use Direct Connect to join a server.",
                     cx - res_.measureText("No saved servers. Use Direct Connect to join a server.", 0.8f * s) * 0.5f,
                     height * 0.4f, 0.8f * s, 0xffcccccc, width, height);
        }
        for (size_t i = 0; i < servers.size() && i < 7; ++i) {
            auto& sv = servers[i];
            std::string label = sv.name + "  [" + sv.address + ":" + std::to_string(sv.port) + "]";
            drawButton(frame, cx - bw * 0.5f, listY + float(i) * 48 * s, bw, bh, label,
                       [sv] { UiAction a; a.type = ActionType::Connect; a.text = sv.address; a.value = sv.port; return a; });
            drawButton(frame, cx + bw * 0.5f + 8 * s, listY + float(i) * 48 * s, 70 * s, bh, "Del",
                       [i] { UiAction a; a.type = ActionType::DeleteServer; a.value = int(i); return a; });
        }
        float by = height - 170 * s;
        drawButton(frame, cx - bw * 0.5f, by, bw, bh, "Direct Connect", [] {
            UiAction a; a.type = ActionType::ShowDirectConnect; return a;
        });
        drawButton(frame, cx - bw * 0.5f, by + 50 * s, bw, bh, "Add Server", [] {
            UiAction a; a.type = ActionType::AddServer; return a;
        });
        drawButton(frame, cx - bw * 0.5f, by + 100 * s, bw, bh, "Back", [] {
            UiAction a; a.type = ActionType::ShowTitle; return a;
        });
        break;
    }
    case Screen::DirectConnect: {
        Resources::Rect white = res_.widget(Resources::kWhite);
        pushQuad(frame, white, 0, 0, width, height, 28, 42, 62, 255, width, height);
        pushText(frame, res_, "Direct Connect", cx - res_.measureText("Direct Connect", 1.3f * s) * 0.5f,
                 40 * s, 1.3f * s, 0xffffffff, width, height);
        pushQuad(frame, res_.widget(Resources::kPanel), cx - 240 * s, 130 * s, 480 * s, 46 * s, 255, 255, 255, 255, width, height);
        std::string addr = addressInput_ + (int(time_ * 2) % 2 ? "_" : "");
        pushText(frame, res_, addr, cx - 225 * s, 140 * s, 0.85f * s, 0xffffffff, width, height, false);
        drawButton(frame, cx - 120 * s, 210 * s, 240 * s, 44 * s, "Connect", [this] {
            UiAction a; a.type = ActionType::Connect; a.text = addressInput_; a.value = port_; return a;
        });
        drawButton(frame, cx - 120 * s, 270 * s, 240 * s, 44 * s, "Cancel", [] {
            UiAction a; a.type = ActionType::ShowTitle; return a;
        });
        break;
    }
    case Screen::Settings: {
        Resources::Rect white = res_.widget(Resources::kWhite);
        pushQuad(frame, white, 0, 0, width, height, 28, 42, 62, 255, width, height);
        pushText(frame, res_, "Options", cx - res_.measureText("Options", 1.3f * s) * 0.5f,
                 30 * s, 1.3f * s, 0xffffffff, width, height);
        auto& st = res_.settings();
        drawButton(frame, cx - 220 * s, 110 * s, 440 * s, 42 * s,
                   "Player Name: " + st.username, [this] { UiAction a; a.type = ActionType::ChangeName; return a; });
        drawButton(frame, cx - 220 * s, 166 * s, 320 * s, 42 * s,
                   "Render Distance: " + std::to_string(st.renderDistance) + " chunks", [] {
                       UiAction a; a.type = ActionType::ChangeRenderDistance; a.value = 1; return a;
                   });
        std::string sens = "Sensitivity: " + std::to_string(int(st.sensitivity * 100)) + "%";
        drawButton(frame, cx - 220 * s, 222 * s, 320 * s, 42 * s, sens, [] {
            UiAction a; a.type = ActionType::CycleSensitivity; return a;
        });
        drawButton(frame, cx - 220 * s, 278 * s, 320 * s, 42 * s,
                   std::string("Show Debug (F3): ") + (st.showDebug ? "ON" : "OFF"), [] {
                       UiAction a; a.type = ActionType::ToggleDebug; return a;
                   });
        drawButton(frame, cx - 120 * s, height - 120 * s, 240 * s, 44 * s, "Done", [] {
            UiAction a; a.type = ActionType::ShowTitle; return a;
        });
        break;
    }
    case Screen::Loading: {
        Resources::Rect white = res_.widget(Resources::kWhite);
        pushQuad(frame, white, 0, 0, width, height, 18, 26, 40, 255, width, height);
        pushText(frame, res_, loadingStatus_, cx - res_.measureText(loadingStatus_, 1.0f * s) * 0.5f,
                 height * 0.45f, 1.0f * s, 0xffffffff, width, height);
        pushQuad(frame, white, cx - 180 * s, height * 0.52f, 360 * s, 14 * s, 60, 60, 70, 255, width, height);
        pushQuad(frame, white, cx - 180 * s, height * 0.52f, 360 * s * loadingProgress_, 14 * s, 90, 200, 120, 255, width, height);
        break;
    }
    case Screen::InGame:
    case Screen::Chat:
        drawHud(ctx);
        drawTouchControls(ctx);
        break;
    case Screen::Pause: {
        drawHud(ctx);
        Resources::Rect white = res_.widget(Resources::kWhite);
        pushQuad(frame, white, 0, 0, width, height, 0, 0, 0, 150, width, height);
        float bw = 300 * s, by = height * 0.30f;
        drawButton(frame, cx - bw * 0.5f, by, bw, 42 * s, "Back to Game", [] {
            UiAction a; a.type = ActionType::Resume; return a;
        });
        drawButton(frame, cx - bw * 0.5f, by + 54 * s, bw, 42 * s, "Options...", [] {
            UiAction a; a.type = ActionType::ShowSettings; return a;
        });
        drawButton(frame, cx - bw * 0.5f, by + 108 * s, bw, 42 * s, "Disconnect", [] {
            UiAction a; a.type = ActionType::Disconnect; return a;
        });
        break;
    }
    case Screen::Inventory:
        drawHud(ctx);
        drawInventory(ctx);
        break;
    case Screen::Disconnected: {
        Resources::Rect white = res_.widget(Resources::kWhite);
        pushQuad(frame, white, 0, 0, width, height, 32, 20, 24, 255, width, height);
        pushText(frame, res_, "Disconnected", cx - res_.measureText("Disconnected", 1.5f * s) * 0.5f,
                 height * 0.25f, 1.5f * s, 0xffff8080, width, height);
        pushText(frame, res_, disconnectReason_, cx - res_.measureText(disconnectReason_, 0.85f * s) * 0.5f,
                 height * 0.38f, 0.85f * s, 0xffffffff, width, height);
        drawButton(frame, cx - 130 * s, height * 0.55f, 260 * s, 44 * s, "Back to Title", [] {
            UiAction a; a.type = ActionType::Resume; return a;
        });
        break;
    }
    }
}

UiAction Ui::pointer(float x, float y, bool down, int button) {
    bool wasDown = mouseDown_;
    mouseDown_ = down;
    if (!down || wasDown) return {};
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
        if (x >= it->x0 && x <= it->x1 && y >= it->y0 && y <= it->y1) {
            UiAction a = it->action();
            switch (a.type) {
            case ActionType::ShowServerList: screen_ = Screen::ServerList; break;
            case ActionType::ShowDirectConnect: screen_ = Screen::DirectConnect; break;
            case ActionType::ShowSettings: screen_ = Screen::Settings; nameInput_ = res_.settings().username; break;
            case ActionType::ShowTitle: screen_ = Screen::Title; break;
            case ActionType::ToggleDebug: res_.settings().showDebug = !res_.settings().showDebug; break;
            case ActionType::CycleSensitivity:
                res_.settings().sensitivity = res_.settings().sensitivity > 0.9f ? 0.2f : res_.settings().sensitivity + 0.2f;
                break;
            case ActionType::AddServer:
                if (!addressInput_.empty()) {
                    res_.servers().push_back({addressInput_, addressInput_, port_});
                    addressInput_.clear();
                }
                break;
            default: break;
            }
            return a;
        }
    }
    return {};
}

UiAction Ui::key(int key, bool down, const std::string& text) {
    if (!down) return {};
    if (screen_ == Screen::DirectConnect || screen_ == Screen::Chat || screen_ == Screen::Settings) {
        if (key == kBackspace) { backspace(); return {}; }
        if (key == kEnter) {
            if (screen_ == Screen::DirectConnect) {
                UiAction a; a.type = ActionType::Connect; a.text = addressInput_; a.value = port_; return a;
            }
            if (screen_ == Screen::Chat) {
                UiAction a; a.type = ActionType::SendChat; a.text = chatInput_;
                chatInput_.clear(); screen_ = Screen::InGame; return a;
            }
        }
        if (key == kEscape) { screen_ = Screen::InGame; return {}; }
        appendText(text);
        return {};
    }
    if (screen_ == Screen::InGame) {
        if (key == kEscape) screen_ = Screen::Pause;
        else if (key == 't' || key == 'T' || key == '/') {
            screen_ = Screen::Chat; chatInput_ = key == '/' ? "/" : "";
        } else if (key == 'e' || key == 'E') {
            UiAction a; a.type = ActionType::OpenInventory; return a;
        }
    } else if (screen_ == Screen::Pause) {
        if (key == kEscape) { UiAction a; a.type = ActionType::Resume; return a; }
    } else if (screen_ == Screen::Inventory) {
        if (key == kEscape || key == 'e' || key == 'E') { UiAction a; a.type = ActionType::CloseInventory; return a; }
    }
    return {};
}

void Ui::appendText(const std::string& s) {
    std::string* dst = nullptr;
    if (screen_ == Screen::DirectConnect) dst = &addressInput_;
    else if (screen_ == Screen::Chat) dst = &chatInput_;
    else if (screen_ == Screen::Settings) dst = &nameInput_;
    if (!dst) return;
    for (char c : s) {
        if (c >= 32 && c < 127 && dst->size() < 128) dst->push_back(c);
    }
    if (screen_ == Screen::Settings) res_.settings().username = nameInput_;
}
void Ui::backspace() {
    std::string* dst = nullptr;
    if (screen_ == Screen::DirectConnect) dst = &addressInput_;
    else if (screen_ == Screen::Chat) dst = &chatInput_;
    else if (screen_ == Screen::Settings) dst = &nameInput_;
    if (dst && !dst->empty()) dst->pop_back();
    if (screen_ == Screen::Settings) res_.settings().username = nameInput_;
}

void Ui::tick(float dt) {
    time_ += dt;
    for (auto& c : chat_) c.age += dt;
    for (auto& t : toasts_) t.age += dt;
    while (!toasts_.empty() && toasts_.front().age > 4.0f) toasts_.erase(toasts_.begin());
    while (chat_.size() > 64) chat_.erase(chat_.begin());
}

void Ui::setLoading(const std::string& status, float progress) {
    loadingStatus_ = status; loadingProgress_ = progress; screen_ = Screen::Loading;
}
void Ui::setDisconnectReason(const std::string& reason) {
    disconnectReason_ = reason; screen_ = Screen::Disconnected;
}
void Ui::pushChat(const std::string& text, uint32_t color) {
    chat_.push_back({text, color, 0});
}
void Ui::showToast(const std::string& text) {
    toasts_.push_back({text, 0xffd0ff90, 0});
}

} // namespace obsidian::ui
