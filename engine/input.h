#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>

namespace obsidian {

enum class Key : std::uint16_t {
    Unknown = 0, A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
    Escape, Enter, Space, Tab, Backspace, LeftShift, RightShift, LeftControl, RightControl,
    LeftAlt, LeftBracket, RightBracket, Semicolon, Apostrophe, Comma, Period, Slash, Backslash,
    Minus, Equals, F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    Up, Down, Left, Right, Delete, Home, End, PageUp, PageDown, RightAlt
};

enum class InputEventType { KeyDown, KeyUp, MouseMove, MouseButton, MouseWheel, TouchDown, TouchMove, TouchUp, Text, Resize, Focus };

struct InputEvent {
    InputEventType type = InputEventType::KeyDown;
    Key key = Key::Unknown;
    std::uint32_t pointer_id = 0;
    int button = 0;
    float x = 0.0f;
    float y = 0.0f;
    float dx = 0.0f;
    float dy = 0.0f;
    float wheel = 0.0f;
    bool pressed = false;
    std::string text;
};

struct TouchPoint {
    std::uint32_t id = 0;
    float x = 0.0f;
    float y = 0.0f;
    bool active = false;
};

class InputState {
public:
    void handle(const InputEvent& event);
    void end_frame();
    bool down(Key key) const;
    bool pressed(Key key) const;
    bool released(Key key) const;
    float mouse_x() const { return mouse_x_; }
    float mouse_y() const { return mouse_y_; }
    float mouse_dx() const { return mouse_dx_; }
    float mouse_dy() const { return mouse_dy_; }
    int wheel() const { return wheel_; }
    bool mouse_down(int button) const;
    bool mouse_pressed(int button) const;
    bool touch_pressed(std::uint32_t id) const;
    bool touch_released(std::uint32_t id) const;
    float touch_dx(std::uint32_t id) const;
    float touch_dy(std::uint32_t id) const;
    const std::array<TouchPoint, 16>& touches() const { return touches_; }
    const std::string& text() const { return text_; }
    bool focused() const { return focused_; }
    void set_focused(bool focused) { focused_ = focused; }
    void clear();

private:
    std::array<bool, 256> down_{};
    std::array<bool, 256> pressed_{};
    std::array<bool, 256> released_{};
    std::array<bool, 8> mouse_down_{};
    std::array<bool, 8> mouse_pressed_{};
    std::array<TouchPoint, 16> touches_{};
    std::array<bool, 16> touch_pressed_{};
    std::array<bool, 16> touch_released_{};
    std::array<float, 16> touch_dx_{};
    std::array<float, 16> touch_dy_{};
    float mouse_x_ = 0.0f;
    float mouse_y_ = 0.0f;
    float mouse_dx_ = 0.0f;
    float mouse_dy_ = 0.0f;
    int wheel_ = 0;
    std::string text_;
    bool focused_ = true;
};

Key key_from_name(const std::string& name);
std::string key_name(Key key);

} // namespace obsidian
