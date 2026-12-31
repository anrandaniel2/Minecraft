#include "engine/input.h"

#include <algorithm>
#include <cctype>

namespace obsidian {
namespace {
std::size_t key_index(Key key) {
    const auto value = static_cast<std::uint16_t>(key);
    return value < 256 ? value : 0;
}
Key letter_key(char letter) {
    const int upper = std::toupper(static_cast<unsigned char>(letter));
    if (upper >= 'A' && upper <= 'Z') return static_cast<Key>(static_cast<std::uint16_t>(Key::A) + upper - 'A');
    if (upper >= '0' && upper <= '9') return static_cast<Key>(static_cast<std::uint16_t>(Key::Num0) + upper - '0');
    return Key::Unknown;
}
} // namespace

void InputState::handle(const InputEvent& event) {
    if (!focused_ && event.type != InputEventType::Focus) return;
    switch (event.type) {
    case InputEventType::KeyDown: {
        const auto index = key_index(event.key);
        if (!down_[index]) pressed_[index] = true;
        down_[index] = true;
        break;
    }
    case InputEventType::KeyUp: {
        const auto index = key_index(event.key);
        if (down_[index]) released_[index] = true;
        down_[index] = false;
        break;
    }
    case InputEventType::MouseMove:
        mouse_dx_ += event.dx;
        mouse_dy_ += event.dy;
        mouse_x_ = event.x;
        mouse_y_ = event.y;
        break;
    case InputEventType::MouseButton: {
        if (event.button < 0 || event.button >= static_cast<int>(mouse_down_.size())) break;
        const auto button = static_cast<std::size_t>(event.button);
        if (event.pressed && !mouse_down_[button]) mouse_pressed_[button] = true;
        mouse_down_[button] = event.pressed;
        mouse_x_ = event.x;
        mouse_y_ = event.y;
        break;
    }
    case InputEventType::MouseWheel:
        wheel_ += static_cast<int>(event.wheel);
        break;
    case InputEventType::TouchDown:
    case InputEventType::TouchMove:
    case InputEventType::TouchUp: {
        if (event.pointer_id >= touches_.size()) break;
        auto& point = touches_[event.pointer_id];
        point.id = event.pointer_id;
        if (event.type == InputEventType::TouchMove) {
            touch_dx_[event.pointer_id] += event.x - point.x;
            touch_dy_[event.pointer_id] += event.y - point.y;
        } else if (event.type == InputEventType::TouchDown) {
            touch_dx_[event.pointer_id] = 0.0f;
            touch_dy_[event.pointer_id] = 0.0f;
            touch_pressed_[event.pointer_id] = true;
            touch_released_[event.pointer_id] = false;
        } else if (event.type == InputEventType::TouchUp) {
            touch_released_[event.pointer_id] = true;
        }
        point.x = event.x;
        point.y = event.y;
        point.active = event.type != InputEventType::TouchUp;
        break;
    }
    case InputEventType::Text:
        text_ += event.text;
        break;
    case InputEventType::Focus:
        focused_ = event.pressed;
        if (!focused_) clear();
        break;
    case InputEventType::Resize:
        break;
    }
}

void InputState::end_frame() {
    pressed_.fill(false);
    released_.fill(false);
    mouse_pressed_.fill(false);
    touch_pressed_.fill(false);
    touch_released_.fill(false);
    touch_dx_.fill(0.0f);
    touch_dy_.fill(0.0f);
    mouse_dx_ = 0.0f;
    mouse_dy_ = 0.0f;
    wheel_ = 0;
    text_.clear();
}

bool InputState::down(Key key) const { return down_[key_index(key)]; }
bool InputState::pressed(Key key) const { return pressed_[key_index(key)]; }
bool InputState::released(Key key) const { return released_[key_index(key)]; }
bool InputState::mouse_down(int button) const {
    return button >= 0 && button < static_cast<int>(mouse_down_.size()) && mouse_down_[button];
}
bool InputState::mouse_pressed(int button) const {
    return button >= 0 && button < static_cast<int>(mouse_pressed_.size()) && mouse_pressed_[button];
}
bool InputState::touch_pressed(std::uint32_t id) const {
    return id < touch_pressed_.size() && touch_pressed_[id];
}
bool InputState::touch_released(std::uint32_t id) const {
    return id < touch_released_.size() && touch_released_[id];
}
float InputState::touch_dx(std::uint32_t id) const {
    return id < touch_dx_.size() ? touch_dx_[id] : 0.0f;
}
float InputState::touch_dy(std::uint32_t id) const {
    return id < touch_dy_.size() ? touch_dy_[id] : 0.0f;
}
void InputState::clear() {
    down_.fill(false);
    pressed_.fill(false);
    released_.fill(false);
    mouse_down_.fill(false);
    mouse_pressed_.fill(false);
    touch_pressed_.fill(false);
    touch_released_.fill(false);
    touch_dx_.fill(0.0f);
    touch_dy_.fill(0.0f);
    for (auto& point : touches_) point.active = false;
    mouse_dx_ = mouse_dy_ = 0.0f;
    wheel_ = 0;
    text_.clear();
}

Key key_from_name(const std::string& name) {
    if (name.size() == 1) return letter_key(name.front());
    if (name == "Escape" || name == "Esc") return Key::Escape;
    if (name == "Enter" || name == "Return") return Key::Enter;
    if (name == "Space") return Key::Space;
    if (name == "Tab") return Key::Tab;
    if (name == "Backspace") return Key::Backspace;
    if (name == "LeftShift") return Key::LeftShift;
    if (name == "RightShift") return Key::RightShift;
    if (name == "LeftControl" || name == "Control") return Key::LeftControl;
    if (name == "RightControl") return Key::RightControl;
    if (name == "LeftAlt" || name == "Alt") return Key::LeftAlt;
    if (name == "RightAlt") return Key::RightAlt;
    if (name == "Up") return Key::Up;
    if (name == "Down") return Key::Down;
    if (name == "Left") return Key::Left;
    if (name == "Right") return Key::Right;
    if (name == "Delete") return Key::Delete;
    return Key::Unknown;
}

std::string key_name(Key key) {
    const auto value = static_cast<std::uint16_t>(key);
    if (value >= static_cast<std::uint16_t>(Key::A) && value <= static_cast<std::uint16_t>(Key::Z))
        return std::string(1, static_cast<char>('A' + value - static_cast<std::uint16_t>(Key::A)));
    if (value >= static_cast<std::uint16_t>(Key::Num0) && value <= static_cast<std::uint16_t>(Key::Num9))
        return std::string(1, static_cast<char>('0' + value - static_cast<std::uint16_t>(Key::Num0)));
    switch (key) {
    case Key::Escape: return "Escape";
    case Key::Enter: return "Enter";
    case Key::Space: return "Space";
    case Key::Tab: return "Tab";
    case Key::Backspace: return "Backspace";
    case Key::LeftShift: return "Left Shift";
    case Key::RightShift: return "Right Shift";
    case Key::LeftControl: return "Left Control";
    case Key::RightControl: return "Right Control";
    case Key::LeftAlt: return "Left Alt";
    case Key::RightAlt: return "Right Alt";
    case Key::Up: return "Up";
    case Key::Down: return "Down";
    case Key::Left: return "Left";
    case Key::Right: return "Right";
    case Key::Delete: return "Delete";
    default: return "Unbound";
    }
}

} // namespace obsidian
