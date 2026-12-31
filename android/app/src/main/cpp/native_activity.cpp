#include "engine/application.h"

#include <android/input.h>
#include <android/looper.h>
#include <android/log.h>
#include <android/native_activity.h>
#include <android/native_window.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>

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
    explicit AndroidApp(ANativeActivity* native_activity) : activity(native_activity), application(320, 180) {}

    void initialize_window() {
        if (!window || initialized) return;
        const auto width = std::max(1, ANativeWindow_getWidth(window));
        const auto height = std::max(1, ANativeWindow_getHeight(window));
        ANativeWindow_setBuffersGeometry(window, width, height, WINDOW_FORMAT_RGBA_8888);
        if (!application.initialize(width, height, window)) {
            __android_log_print(ANDROID_LOG_ERROR, kLogTag, "native renderer initialization failed");
            return;
        }
        initialized = true;
        resumed = true;
    }

    void present() {
        if (!window || !initialized || !application.renderer()) return;
        const auto* renderer = application.renderer();
        const int width = renderer->width();
        const int height = renderer->height();
        if (width <= 0 || height <= 0 || !renderer->pixels()) return;
        ANativeWindow_setBuffersGeometry(window, width, height, WINDOW_FORMAT_RGBA_8888);
        ARect dirty{};
        ANativeWindowBuffer* buffer = nullptr;
        if (ANativeWindow_lock(window, &dirty, &buffer) != 0 || !buffer || !buffer->bits) return;
        const auto* source = renderer->pixels();
        auto* destination = static_cast<std::uint8_t*>(buffer->bits);
        const int copy_width = std::min(width, dirty.right - dirty.left);
        const int copy_height = std::min(height, dirty.bottom - dirty.top);
        for (int y = 0; y < copy_height; ++y) {
            std::memcpy(destination + static_cast<std::size_t>(y) * buffer->stride * 4,
                        source + static_cast<std::size_t>(y) * width * 4,
                        static_cast<std::size_t>(copy_width) * 4);
        }
        ANativeWindow_unlockAndPost(window);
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
                          action_type == AMOTION_EVENT_ACTION_POINTER_DOWN && i == pointer_index
                              ? obsidian::InputEventType::TouchDown : obsidian::InputEventType::TouchMove;
            output.pointer_id = AMotionEvent_getPointerId(event, i);
            output.x = AMotionEvent_getX(event, i);
            output.y = AMotionEvent_getY(event, i);
            application.handle(output);
        }
    }

    void process_input() {
        if (!input_queue) return;
        AInputEvent* event = nullptr;
        while (AInputQueue_getEvent(input_queue, &event) >= 0 && event) {
            const auto type = AInputEvent_getType(event);
            bool handled = false;
            if (type == AINPUT_EVENT_TYPE_KEY) { key_event(event); handled = true; }
            else if (type == AINPUT_EVENT_TYPE_MOTION) { touch_event(event); handled = true; }
            AInputQueue_finishEvent(input_queue, event, handled ? 1 : 0);
            event = nullptr;
        }
    }

    void run() {
        auto previous = std::chrono::steady_clock::now();
        while (!destroyed) {
            int events = 0;
            android_poll_source* source = nullptr;
            const int timeout = resumed && window && initialized ? 16 : -1;
            const auto identifier = ALooper_pollOnce(timeout, nullptr, &events,
                                                      reinterpret_cast<void**>(&source));
            if (identifier >= 0 && source) source->process(activity, source);
            if (destroyed) break;
            process_input();
            if (!resumed || !window || !initialized) continue;
            const auto now = std::chrono::steady_clock::now();
            const float delta = std::chrono::duration<float>(now - previous).count();
            previous = now;
            application.tick(delta);
            present();
        }
    }

    ANativeActivity* activity = nullptr;
    AInputQueue* input_queue = nullptr;
    ANativeWindow* window = nullptr;
    obsidian::Application application;
    std::thread thread;
    bool initialized = false;
    bool resumed = false;
    bool destroyed = false;
};

AndroidApp* from(ANativeActivity* activity) {
    return activity ? static_cast<AndroidApp*>(activity->instance) : nullptr;
}

void on_start(ANativeActivity*) {}
void on_stop(ANativeActivity*) {}
void on_resume(ANativeActivity* activity) {
    if (auto* app = from(activity)) { app->resumed = true; app->application.input().set_focused(true); }
}
void on_pause(ANativeActivity* activity) {
    if (auto* app = from(activity)) { app->resumed = false; app->application.input().set_focused(false); }
}
void on_save_instance_state(ANativeActivity*, size_t* size) { if (size) *size = 0; }
void on_next_text_input(ANativeActivity* activity, char* text) {
    if (auto* app = from(activity); app && text) {
        obsidian::InputEvent event;
        event.type = obsidian::InputEventType::Text;
        event.text = text;
        app->application.handle(event);
    }
}
void on_window_created(ANativeActivity* activity, ANativeWindow* window) {
    if (auto* app = from(activity)) { app->window = window; app->initialize_window(); }
}
void on_window_resized(ANativeActivity* activity, ANativeWindow* window) {
    if (auto* app = from(activity)) {
        app->window = window;
        if (app->initialized) app->application.resize(ANativeWindow_getWidth(window), ANativeWindow_getHeight(window));
    }
}
void on_window_redraw(ANativeActivity* activity, ANativeWindow* window) {
    if (auto* app = from(activity)) { app->window = window; app->present(); }
}
void on_window_destroyed(ANativeActivity* activity, ANativeWindow*) {
    if (auto* app = from(activity)) { app->window = nullptr; app->resumed = false; }
}
void on_input_created(ANativeActivity* activity, AInputQueue* queue) {
    if (auto* app = from(activity)) app->input_queue = queue;
}
void on_input_destroyed(ANativeActivity* activity, AInputQueue*) {
    if (auto* app = from(activity)) app->input_queue = nullptr;
}
void on_content_rect_changed(ANativeActivity* activity, const ARect*) {
    if (auto* app = from(activity); app && app->window)
        app->application.resize(ANativeWindow_getWidth(app->window), ANativeWindow_getHeight(app->window));
}
void on_configuration_changed(ANativeActivity* activity) {
    if (auto* app = from(activity); app && app->window)
        app->application.resize(ANativeWindow_getWidth(app->window), ANativeWindow_getHeight(app->window));
}
void on_low_memory(ANativeActivity*) {}
void on_destroy(ANativeActivity* activity) {
    auto* app = from(activity);
    if (!app) return;
    app->destroyed = true;
    if (activity->looper) ALooper_wake(activity->looper);
    if (app->thread.joinable()) app->thread.join();
    app->application.shutdown();
    delete app;
    activity->instance = nullptr;
}

} // namespace

extern "C" void ANativeActivity_onCreate(ANativeActivity* activity, void*, size_t) {
    if (!activity || !activity->callbacks) return;
    auto* app = new AndroidApp(activity);
    activity->instance = app;
    activity->callbacks->onStart = on_start;
    activity->callbacks->onResume = on_resume;
    activity->callbacks->onSaveInstanceState = on_save_instance_state;
    activity->callbacks->onPause = on_pause;
    activity->callbacks->onStop = on_stop;
    activity->callbacks->onDestroy = on_destroy;
    activity->callbacks->onNextTextInput = on_next_text_input;
    activity->callbacks->onNativeWindowCreated = on_window_created;
    activity->callbacks->onNativeWindowResized = on_window_resized;
    activity->callbacks->onNativeWindowRedrawNeeded = on_window_redraw;
    activity->callbacks->onNativeWindowDestroyed = on_window_destroyed;
    activity->callbacks->onInputQueueCreated = on_input_created;
    activity->callbacks->onInputQueueDestroyed = on_input_destroyed;
    activity->callbacks->onContentRectChanged = on_content_rect_changed;
    activity->callbacks->onConfigurationChanged = on_configuration_changed;
    activity->callbacks->onLowMemory = on_low_memory;
    app->thread = std::thread([app] { app->run(); });
}
