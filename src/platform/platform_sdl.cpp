// SDL3 platform backend. Compiled only when the build defines
// OBSIDIAN_HAS_SDL3 (CMake finds SDL3). The backend owns one window created
// with the Vulkan flag so the Vulkan layer can build a surface from it;
// input is polled per frame into the shared InputState model.
#if defined(OBSIDIAN_HAS_SDL3)

#include "platform.hpp"

#include "../engine/core/log.hpp"
#include <SDL3/SDL.h>
#include <unordered_map>

namespace obsidian {
namespace {

Key to_key(SDL_Scancode scancode) {
    switch (scancode) {
        case SDL_SCANCODE_A: return Key::A;
        case SDL_SCANCODE_B: return Key::B;
        case SDL_SCANCODE_C: return Key::C;
        case SDL_SCANCODE_D: return Key::D;
        case SDL_SCANCODE_E: return Key::E;
        case SDL_SCANCODE_F: return Key::F;
        case SDL_SCANCODE_G: return Key::G;
        case SDL_SCANCODE_H: return Key::H;
        case SDL_SCANCODE_I: return Key::I;
        case SDL_SCANCODE_J: return Key::J;
        case SDL_SCANCODE_K: return Key::K;
        case SDL_SCANCODE_L: return Key::L;
        case SDL_SCANCODE_M: return Key::M;
        case SDL_SCANCODE_N: return Key::N;
        case SDL_SCANCODE_O: return Key::O;
        case SDL_SCANCODE_P: return Key::P;
        case SDL_SCANCODE_Q: return Key::Q;
        case SDL_SCANCODE_R: return Key::R;
        case SDL_SCANCODE_S: return Key::S;
        case SDL_SCANCODE_T: return Key::T;
        case SDL_SCANCODE_U: return Key::U;
        case SDL_SCANCODE_V: return Key::V;
        case SDL_SCANCODE_W: return Key::W;
        case SDL_SCANCODE_X: return Key::X;
        case SDL_SCANCODE_Y: return Key::Y;
        case SDL_SCANCODE_Z: return Key::Z;
        case SDL_SCANCODE_0: return Key::Num0;
        case SDL_SCANCODE_1: return Key::Num1;
        case SDL_SCANCODE_2: return Key::Num2;
        case SDL_SCANCODE_3: return Key::Num3;
        case SDL_SCANCODE_4: return Key::Num4;
        case SDL_SCANCODE_5: return Key::Num5;
        case SDL_SCANCODE_6: return Key::Num6;
        case SDL_SCANCODE_7: return Key::Num7;
        case SDL_SCANCODE_8: return Key::Num8;
        case SDL_SCANCODE_9: return Key::Num9;
        case SDL_SCANCODE_SPACE: return Key::Space;
        case SDL_SCANCODE_LSHIFT:
        case SDL_SCANCODE_RSHIFT: return Key::Shift;
        case SDL_SCANCODE_LCTRL:
        case SDL_SCANCODE_RCTRL: return Key::Control;
        case SDL_SCANCODE_ESCAPE: return Key::Esc;
        case SDL_SCANCODE_RETURN: return Key::Enter;
        case SDL_SCANCODE_TAB: return Key::Tab;
        case SDL_SCANCODE_BACKSPACE: return Key::Backspace;
        case SDL_SCANCODE_LEFT: return Key::Left;
        case SDL_SCANCODE_RIGHT: return Key::Right;
        case SDL_SCANCODE_UP: return Key::Up;
        case SDL_SCANCODE_DOWN: return Key::Down;
        case SDL_SCANCODE_HOME: return Key::Home;
        case SDL_SCANCODE_END: return Key::End;
        case SDL_SCANCODE_PAGEUP: return Key::PageUp;
        case SDL_SCANCODE_PAGEDOWN: return Key::PageDown;
        case SDL_SCANCODE_DELETE: return Key::Delete;
        case SDL_SCANCODE_F1: return Key::F1;
        case SDL_SCANCODE_F2: return Key::F2;
        case SDL_SCANCODE_F3: return Key::F3;
        case SDL_SCANCODE_F4: return Key::F4;
        case SDL_SCANCODE_F5: return Key::F5;
        case SDL_SCANCODE_F6: return Key::F6;
        case SDL_SCANCODE_F7: return Key::F7;
        case SDL_SCANCODE_F8: return Key::F8;
        case SDL_SCANCODE_F9: return Key::F9;
        case SDL_SCANCODE_F10: return Key::F10;
        case SDL_SCANCODE_F11: return Key::F11;
        case SDL_SCANCODE_F12: return Key::F12;
        default: return Key::Unknown;
    }
}

class SdlPlatform final : public IPlatform {
public:
    bool init(const WindowConfig& config) override {
        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
            LOG_ERROR(std::string("SDL_Init failed: ") + SDL_GetError());
            return false;
        }
        window_ = SDL_CreateWindow(config.title.c_str(), config.width, config.height,
                                     SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE);
        if (!window_) {
            LOG_ERROR(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
            SDL_Quit();
            return false;
        }
        SDL_GetWindowSize(window_, &width_, &height_);
        // Relative mouse mode is engaged by the application when capturing.
        return true;
    }

    std::vector<PlatformEvent> poll_events() override {
        std::vector<PlatformEvent> out;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            PlatformEvent e;
            switch (event.type) {
                case SDL_EVENT_QUIT:
                    e.kind = PlatformEvent::Kind::Close;
                    break;
                case SDL_EVENT_WINDOW_RESIZED:
                    e.kind = PlatformEvent::Kind::Resize;
                    e.width = event.window.data1;
                    e.height = event.window.data2;
                    width_ = e.width;
                    height_ = e.height;
                    break;
                case SDL_EVENT_KEY_DOWN:
                    e.kind = PlatformEvent::Kind::KeyDown;
                    e.key = to_key(event.key.scancode);
                    e.repeat = event.key.repeat;
                    break;
                case SDL_EVENT_KEY_UP:
                    e.kind = PlatformEvent::Kind::KeyUp;
                    e.key = to_key(event.key.scancode);
                    break;
                case SDL_EVENT_TEXT_INPUT:
                    e.kind = PlatformEvent::Kind::Char;
                    e.codepoint = event.text.text ? static_cast<uint32_t>(event.text.text[0]) : 0;
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                    e.kind = PlatformEvent::Kind::MouseButtonDown;
                    e.button = event.button.button == SDL_BUTTON_LEFT ? 0
                               : event.button.button == SDL_BUTTON_RIGHT ? 1 : 2;
                    break;
                case SDL_EVENT_MOUSE_BUTTON_UP:
                    e.kind = PlatformEvent::Kind::MouseButtonUp;
                    e.button = event.button.button == SDL_BUTTON_LEFT ? 0
                               : event.button.button == SDL_BUTTON_RIGHT ? 1 : 2;
                    break;
                case SDL_EVENT_MOUSE_MOTION:
                    e.kind = PlatformEvent::Kind::MouseMove;
                    input_.mouse_dx += event.motion.xrel;
                    input_.mouse_dy += event.motion.yrel;
                    input_.mouse_x = event.motion.x;
                    input_.mouse_y = event.motion.y;
                    e.x = event.motion.x;
                    e.y = event.motion.y;
                    break;
                case SDL_EVENT_MOUSE_WHEEL:
                    e.kind = PlatformEvent::Kind::MouseWheel;
                    e.x = event.wheel.y;
                    input_.wheel += event.wheel.y;
                    break;
                case SDL_EVENT_FINGER_DOWN:
                    e.kind = PlatformEvent::Kind::TouchDown;
                    e.touch_id = static_cast<int>(event.tfinger.fingerID);
                    e.x = event.tfinger.x * static_cast<float>(width_);
                    e.y = event.tfinger.y * static_cast<float>(height_);
                    break;
                case SDL_EVENT_FINGER_UP:
                    e.kind = PlatformEvent::Kind::TouchUp;
                    e.touch_id = static_cast<int>(event.tfinger.fingerID);
                    break;
                case SDL_EVENT_FINGER_MOTION:
                    e.kind = PlatformEvent::Kind::TouchMove;
                    e.touch_id = static_cast<int>(event.tfinger.fingerID);
                    e.x = event.tfinger.x * static_cast<float>(width_);
                    e.y = event.tfinger.y * static_cast<float>(height_);
                    break;
                default:
                    continue;
            }
            apply(e);
            out.push_back(e);
        }
        refresh_keyboard_state();
        return out;
    }

    InputState& input() override { return input_; }
    void shutdown() override {
        if (window_) SDL_DestroyWindow(window_);
        window_ = nullptr;
        SDL_Quit();
    }
    int width() const override { return width_; }
    int height() const override { return height_; }
    void* native_window_handle() override { return window_; }
    bool is_headless() const override { return false; }

    // Extra (not in IPlatform): used by the Vulkan layer through the
    // application when both SDL3 and Vulkan are compiled in.
    SDL_Window* sdl_window() const { return window_; }
    void set_relative_mouse(bool enabled) {
        if (window_) SDL_SetWindowRelativeMouseMode(window_, enabled);
    }

private:
    void apply(const PlatformEvent& e) {
        if (e.kind == PlatformEvent::Kind::KeyDown && e.key != Key::Unknown)
            input_.keys[static_cast<size_t>(e.key)] = true;
        if (e.kind == PlatformEvent::Kind::KeyUp && e.key != Key::Unknown)
            input_.keys[static_cast<size_t>(e.key)] = false;
        if (e.kind == PlatformEvent::Kind::MouseButtonDown && e.button >= 0 && e.button < 3)
            input_.mouse_down[e.button] = true;
        if (e.kind == PlatformEvent::Kind::MouseButtonUp && e.button >= 0 && e.button < 3)
            input_.mouse_down[e.button] = false;
    }
    void refresh_keyboard_state() {
        int count = 0;
        const bool* state = SDL_GetKeyboardState(&count);
        (void)state; // event-driven state above is authoritative for edges
    }
    SDL_Window* window_ = nullptr;
    InputState input_;
    int width_ = 0, height_ = 0;
};

} // namespace

std::unique_ptr<IPlatform> create_sdl_platform() {
    auto platform = std::make_unique<SdlPlatform>();
    if (!platform->init(WindowConfig{})) return nullptr;
    return platform;
}

// Vulkan surface creation helper (SDL_Vulkan_*), linked by the application
// only when both SDL3 and Vulkan are compiled in. Kept here so the Vulkan
// TU stays window-system independent.
#if defined(OBSIDIAN_HAS_VULKAN)
#include <SDL3/SDL_vulkan.h>
#include <vulkan/vulkan.h>
bool sdl_create_vulkan_surface(IPlatform* platform, VkInstance instance, void** out_surface) {
    auto* sdl_platform = static_cast<SdlPlatform*>(platform);
    if (!sdl_platform || !sdl_platform->sdl_window()) return false;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    if (!SDL_Vulkan_CreateSurface(sdl_platform->sdl_window(), instance, nullptr, &surface))
        return false;
    *out_surface = surface;
    return true;
}
#endif

} // namespace obsidian

#endif // OBSIDIAN_HAS_SDL3
