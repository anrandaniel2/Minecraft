#pragma once
// Platform abstraction. The engine owns the application lifecycle; a
// platform backend only supplies windows, input and (where available) a
// Vulkan surface. HeadlessPlatform is the default/testing backend and
// queues synthetic events, so the full simulation is drivable without a
// display. SDL3 backend (platform_sdl.cpp) is compiled only when
// OBSIDIAN_HAS_SDL3 is defined by the build.
#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

namespace obsidian {

enum class Key : int {
    Unknown = 0,
    // Printable keys use their (uppercase) ASCII codes as stable ids.
    A = 'A', B = 'B', C = 'C', D = 'D', E = 'E', F = 'F', G = 'G', H = 'H', I = 'I',
    J = 'J', K = 'K', L = 'L', M = 'M', N = 'N', O = 'O', P = 'P', Q = 'Q', R = 'R',
    S = 'S', T = 'T', U = 'U', V = 'V', W = 'W', X = 'X', Y = 'Y', Z = 'Z',
    Num0 = '0', Num1 = '1', Num2 = '2', Num3 = '3', Num4 = '4', Num5 = '5', Num6 = '6',
    Num7 = '7', Num8 = '8', Num9 = '9',
    Space = 256, Shift, Control, Esc, Enter, Tab, Backspace,
    Left, Right, Up, Down, Home, End, PageUp, PageDown, Delete,
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    Count
};

struct TouchPoint {
    int id = 0;
    float x = 0.0f, y = 0.0f; // pixels
    bool down = false;
};

struct InputState {
    std::array<bool, static_cast<size_t>(Key::Count)> keys{};
    bool mouse_down[3] = {false, false, false};
    float mouse_x = 0.0f, mouse_y = 0.0f;
    float mouse_dx = 0.0f, mouse_dy = 0.0f; // accumulated since last frame
    float wheel = 0.0f;
    std::vector<TouchPoint> touches;
    bool key_down(Key k) const { return keys[static_cast<size_t>(k)]; }
    void clear_deltas() { mouse_dx = mouse_dy = wheel = 0.0f; }
};

struct PlatformEvent {
    enum class Kind : uint8_t {
        Close, Resize, KeyDown, KeyUp, Char,
        MouseButtonDown, MouseButtonUp, MouseMove, MouseWheel,
        TouchDown, TouchMove, TouchUp,
    };
    Kind kind = Kind::Close;
    Key key = Key::Unknown;
    uint32_t codepoint = 0;          // Char
    int button = 0;                  // mouse buttons 0..2
    int touch_id = 0;
    float x = 0.0f, y = 0.0f;        // pixels / deltas for MouseMove
    int width = 0, height = 0;       // Resize
    bool repeat = false;
};

struct WindowConfig {
    std::string title = "Obsidian";
    int width = 1280;
    int height = 720;
};

class IPlatform {
public:
    virtual ~IPlatform() = default;
    virtual bool init(const WindowConfig& config) = 0;
    // Drains pending OS/synthetic events into `out` and refreshes input().
    virtual std::vector<PlatformEvent> poll_events() = 0;
    virtual InputState& input() = 0;
    virtual void shutdown() = 0;
    virtual int width() const = 0;
    virtual int height() const = 0;
    // Opaque native window handle for Vulkan surface creation, or nullptr
    // when the backend cannot provide one (headless).
    virtual void* native_window_handle() { return nullptr; }
    virtual bool is_headless() const = 0;
};

// Default backend: no window, synthetic event queue, scriptable resize.
class HeadlessPlatform : public IPlatform {
public:
    bool init(const WindowConfig& config) override {
        width_ = config.width;
        height_ = config.height;
        initialized_ = true;
        return true;
    }
    std::vector<PlatformEvent> poll_events() override {
        std::vector<PlatformEvent> out;
        while (!queue_.empty()) {
            PlatformEvent e = queue_.front();
            queue_.pop_front();
            apply(e);
            out.push_back(e);
        }
        return out;
    }
    InputState& input() override { return input_; }
    void shutdown() override { initialized_ = false; }
    int width() const override { return width_; }
    int height() const override { return height_; }
    bool is_headless() const override { return true; }
    bool initialized() const { return initialized_; }

    void push_event(const PlatformEvent& e) { queue_.push_back(e); }
    void push_key(Key key, bool down) {
        PlatformEvent e;
        e.kind = down ? PlatformEvent::Kind::KeyDown : PlatformEvent::Kind::KeyUp;
        e.key = key;
        push_event(e);
    }
    void set_resize(int w, int h) {
        PlatformEvent e;
        e.kind = PlatformEvent::Kind::Resize;
        e.width = w;
        e.height = h;
        push_event(e);
    }

private:
    void apply(const PlatformEvent& e) {
        switch (e.kind) {
            case PlatformEvent::Kind::KeyDown:
                if (e.key != Key::Unknown) input_.keys[static_cast<size_t>(e.key)] = true;
                break;
            case PlatformEvent::Kind::KeyUp:
                if (e.key != Key::Unknown) input_.keys[static_cast<size_t>(e.key)] = false;
                break;
            case PlatformEvent::Kind::MouseButtonDown:
                if (e.button >= 0 && e.button < 3) input_.mouse_down[e.button] = true;
                break;
            case PlatformEvent::Kind::MouseButtonUp:
                if (e.button >= 0 && e.button < 3) input_.mouse_down[e.button] = false;
                break;
            case PlatformEvent::Kind::MouseMove:
                input_.mouse_dx += e.x - input_.mouse_x;
                input_.mouse_dy += e.y - input_.mouse_y;
                input_.mouse_x = e.x;
                input_.mouse_y = e.y;
                break;
            case PlatformEvent::Kind::MouseWheel: input_.wheel += e.x; break;
            case PlatformEvent::Kind::Resize: width_ = e.width; height_ = e.height; break;
            default: break;
        }
    }
    InputState input_;
    std::deque<PlatformEvent> queue_;
    int width_ = 0, height_ = 0;
    bool initialized_ = false;
};

// Creates the best available platform: SDL3 window when compiled in,
// otherwise headless (with a log line explaining the fallback).
std::unique_ptr<IPlatform> create_platform();

// Splits an input state into the movement axes the simulation consumes.
// forward: W=+1/S=-1, strafe: A=+1 (left)/D=-1, matching Bedrock convention
// where a positive strafe axis is leftward.
inline void movement_axes(const InputState& input, double& forward, double& strafe) {
    forward = 0.0;
    strafe = 0.0;
    if (input.key_down(Key::W) || input.key_down(Key::Up)) forward += 1.0;
    if (input.key_down(Key::S) || input.key_down(Key::Down)) forward -= 1.0;
    if (input.key_down(Key::A) || input.key_down(Key::Left)) strafe += 1.0;
    if (input.key_down(Key::D) || input.key_down(Key::Right)) strafe -= 1.0;
}

} // namespace obsidian
