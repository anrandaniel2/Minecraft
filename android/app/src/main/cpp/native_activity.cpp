#include "engine/application.h"

#include <android/input.h>
#include <android/looper.h>
#include <android/log.h>
#include <android/native_window.h>
#include <android_native_app_glue.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>

namespace {

constexpr const char* kLogTag = "Obsidian";

obsidian::Key android_key(int32_t code) {
    using obsidian::Key;
    if (code >= AKEYCODE_A && code <= AKEYCODE_Z)
        return static_cast<Key>(static_cast<std::uint16_t>(Key::A) + code - AKEYCODE_A);
    if (code >= AKEYCODE_0 && code <= AKEYCODE_9)
        return static_cast<Key>(static_cast<std::uint16_t>(Key::Num0) + code - AKEYCODE_0);
    switch (code) {
    case AKEYCODE_ESCAPE: case AKEYCODE_BACK: return Key::Escape;
    case AKEYCODE_ENTER: return Key::Enter;
    case AKEYCODE_SPACE: return Key::Space;
    case AKEYCODE_TAB: return Key::Tab;
    case AKEYCODE_DEL: return Key::Backspace;
    case AKEYCODE_SHIFT_LEFT: return Key::LeftShift;
    case AKEYCODE_SHIFT_RIGHT: return Key::RightShift;
    case AKEYCODE_CTRL_LEFT: return Key::LeftControl;
    case AKEYCODE_CTRL_RIGHT: return Key::RightControl;
    case AKEYCODE_ALT_LEFT: return Key::LeftAlt;
    case AKEYCODE_ALT_RIGHT: return Key::RightAlt;
    case AKEYCODE_DPAD_UP: return Key::Up;
    case AKEYCODE_DPAD_DOWN: return Key::Down;
    case AKEYCODE_DPAD_LEFT: return Key::Left;
    case AKEYCODE_DPAD_RIGHT: return Key::Right;
    case AKEYCODE_F1: return Key::F1;
    case AKEYCODE_F2: return Key::F2;
    case AKEYCODE_F3: return Key::F3;
    case AKEYCODE_F4: return Key::F4;
    default: return Key::Unknown;
    }
}

void send_text(obsidian::Application& application, std::uint32_t codepoint) {
    if (codepoint < 32 || codepoint == 127 || codepoint > 0x10ffff) return;
    std::string utf8;
    if (codepoint <= 0x7f) utf8.push_back(static_cast<char>(codepoint));
    else if (codepoint <= 0x7ff) {
        utf8.push_back(static_cast<char>(0xc0 | (codepoint >> 6)));
        utf8.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    } else if (codepoint <= 0xffff) {
        utf8.push_back(static_cast<char>(0xe0 | (codepoint >> 12)));
        utf8.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
        utf8.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    } else {
        utf8.push_back(static_cast<char>(0xf0 | (codepoint >> 18)));
        utf8.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3f)));
        utf8.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
        utf8.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    }
    obsidian::InputEvent event;
    event.type = obsidian::InputEventType::Text;
    event.text = std::move(utf8);
    application.handle(event);
}

struct AndroidApp {
    explicit AndroidApp(android_app* app) : state(app), application(320, 180) {}

    void initialize_window() {
        if (!state->window || initialized) return;
        const auto width = std::max(1, ANativeWindow_getWidth(state->window));
        const auto height = std::max(1, ANativeWindow_getHeight(state->window));
        if (ANativeWindow_setBuffersGeometry(state->window, width, height, WINDOW_FORMAT_RGBA_8888) < 0) {
            __android_log_print(ANDROID_LOG_ERROR, kLogTag, "could not configure native window");
            return;
        }
        if (!application.initialize(width, height, state->window)) {
            __android_log_print(ANDROID_LOG_ERROR, kLogTag, "native renderer initialization failed");
            return;
        }
        initialized = true;
    }

    void present() {
        if (!state->window || !initialized || !application.renderer()) return;
        const auto* renderer = application.renderer();
        const int width = renderer->width();
        const int height = renderer->height();
        const auto* source = renderer->pixels();
        if (width <= 0 || height <= 0 || !source) return;
        if (ANativeWindow_setBuffersGeometry(state->window, width, height, WINDOW_FORMAT_RGBA_8888) < 0)
            return;

        ANativeWindow_Buffer buffer{};
        ARect dirty{0, 0, width, height};
        if (ANativeWindow_lock(state->window, &buffer, &dirty) != 0 || !buffer.bits) return;

        const int left = std::max(0, std::min(dirty.left, std::min(width, buffer.width)));
        const int top = std::max(0, std::min(dirty.top, std::min(height, buffer.height)));
        const int right = std::min({dirty.right, width, buffer.width});
        const int bottom = std::min({dirty.bottom, height, buffer.height});
        if (right > left && bottom > top) {
            const auto* source_bytes = reinterpret_cast<const std::uint8_t*>(source);
            auto* destination = static_cast<std::uint8_t*>(buffer.bits);
            for (int y = top; y < bottom; ++y) {
                const auto* row_source = source_bytes +
                    (static_cast<std::size_t>(y) * width + left) * 4;
                auto* row_destination = destination +
                    (static_cast<std::size_t>(y) * buffer.stride + left) * 4;
                std::memcpy(row_destination, row_source,
                            static_cast<std::size_t>(right - left) * 4);
            }
        }
        ANativeWindow_unlockAndPost(state->window);
    }

    void key_event(const AInputEvent* event) {
        const auto action = AKeyEvent_getAction(event);
        const auto code = AKeyEvent_getKeyCode(event);
        const auto key = android_key(code);
        if (key == obsidian::Key::Unknown) return;
        obsidian::InputEvent output;
        output.type = action == AKEY_EVENT_ACTION_DOWN ? obsidian::InputEventType::KeyDown
                                                       : obsidian::InputEventType::KeyUp;
        output.key = key;
        output.pressed = action == AKEY_EVENT_ACTION_DOWN;
        application.handle(output);
        if (action == AKEY_EVENT_ACTION_DOWN) {
            if (code >= AKEYCODE_A && code <= AKEYCODE_Z) send_text(application, 'a' + code - AKEYCODE_A);
            else if (code >= AKEYCODE_0 && code <= AKEYCODE_9) send_text(application, '0' + code - AKEYCODE_0);
            else if (code == AKEYCODE_SPACE) send_text(application, ' ');
        }
    }

    void touch_event(const AInputEvent* event) {
        const auto action = AMotionEvent_getAction(event);
        const auto action_type = action & AMOTION_EVENT_ACTION_MASK;
        const auto pointer_index = (action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
                                   AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
        const auto count = AMotionEvent_getPointerCount(event);
        if (action_type == AMOTION_EVENT_ACTION_CANCEL) {
            for (int i = 0; i < count; ++i) {
                obsidian::InputEvent output;
                output.type = obsidian::InputEventType::TouchUp;
                output.pointer_id = AMotionEvent_getPointerId(event, i);
                application.handle(output);
            }
            return;
        }
        if (action_type == AMOTION_EVENT_ACTION_UP || action_type == AMOTION_EVENT_ACTION_POINTER_UP) {
            if (pointer_index >= count) return;
            obsidian::InputEvent output;
            output.type = obsidian::InputEventType::TouchUp;
            output.pointer_id = AMotionEvent_getPointerId(event, pointer_index);
            output.x = AMotionEvent_getX(event, pointer_index);
            output.y = AMotionEvent_getY(event, pointer_index);
            application.handle(output);
            return;
        }
        for (int i = 0; i < count; ++i) {
            obsidian::InputEvent output;
            output.type = action_type == AMOTION_EVENT_ACTION_DOWN ||
                          (action_type == AMOTION_EVENT_ACTION_POINTER_DOWN && i == pointer_index)
                              ? obsidian::InputEventType::TouchDown : obsidian::InputEventType::TouchMove;
            output.pointer_id = AMotionEvent_getPointerId(event, i);
            output.x = AMotionEvent_getX(event, i);
            output.y = AMotionEvent_getY(event, i);
            application.handle(output);
        }
    }

    void run() {
        auto previous = std::chrono::steady_clock::now();
        while (!state->destroyRequested) {
            android_poll_source* source = nullptr;
            const int timeout = resumed && state->window && initialized ? 16 : -1;
            const int identifier = ALooper_pollOnce(timeout, nullptr, nullptr,
                                                     reinterpret_cast<void**>(&source));
            if (identifier == ALOOPER_POLL_ERROR) {
                __android_log_print(ANDROID_LOG_ERROR, kLogTag, "looper polling failed");
                break;
            }
            if (source) source->process(state, source);
            if (state->destroyRequested) break;
            if (!resumed || !state->window || !initialized) continue;
            const auto now = std::chrono::steady_clock::now();
            const float delta = std::chrono::duration<float>(now - previous).count();
            previous = now;
            application.tick(delta);
            present();
        }
    }

    android_app* state = nullptr;
    obsidian::Application application;
    bool initialized = false;
    bool resumed = false;
};

void handle_command(android_app* state, int32_t command) {
    auto* app = static_cast<AndroidApp*>(state->userData);
    if (!app) return;
    switch (command) {
    case APP_CMD_INIT_WINDOW:
        app->initialize_window();
        break;
    case APP_CMD_TERM_WINDOW:
        app->initialized = false;
        break;
    case APP_CMD_GAINED_FOCUS:
    case APP_CMD_RESUME:
        app->resumed = true;
        app->application.input().set_focused(true);
        break;
    case APP_CMD_LOST_FOCUS:
    case APP_CMD_PAUSE:
        app->resumed = false;
        app->application.input().set_focused(false);
        break;
    case APP_CMD_CONFIG_CHANGED:
    case APP_CMD_CONTENT_RECT_CHANGED:
        if (state->window && app->application.initialized())
            app->application.resize(ANativeWindow_getWidth(state->window),
                                    ANativeWindow_getHeight(state->window));
        break;
    default:
        break;
    }
}

int32_t handle_input(android_app* state, AInputEvent* event) {
    auto* app = static_cast<AndroidApp*>(state->userData);
    if (!app || !event) return 0;
    if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_KEY) {
        app->key_event(event);
        return 1;
    }
    if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_MOTION) {
        app->touch_event(event);
        return 1;
    }
    return 0;
}

} // namespace

void android_main(android_app* state) {
    if (!state) return;
    {
        AndroidApp app(state);
        state->userData = &app;
        state->onAppCmd = handle_command;
        state->onInputEvent = handle_input;
        app.run();
    }
    state->userData = nullptr;
    state->onAppCmd = nullptr;
    state->onInputEvent = nullptr;
}
