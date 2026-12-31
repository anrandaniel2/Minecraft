// Obsidian - Android native activity bridge.
#include "core/Log.h"
#include "game/GameClient.h"
#include "render/VulkanDevice.h"
#include "ui/Resources.h"

#include <android/native_activity.h>
#include <android/choreographer.h>
#include <android/log.h>
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <android/input.h>
#include <android/window.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <cstdint>
#include <cstring>
#include <chrono>
#include <mutex>

#define LOG_TAG "Obsidian"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)

namespace {

// Clear the ANativeWindow to a solid color. Used as a software fallback when
// the Vulkan renderer is unavailable, so the screen shows the sky color
// instead of going pure black.
void clearWindow(ANativeWindow* window, float r, float g, float b) {
    if (!window) return;
    ANativeWindow_Buffer buffer{};
    if (ANativeWindow_lock(window, &buffer, nullptr) != 0) return;
    if (buffer.format == WINDOW_FORMAT_RGBA_8888 && buffer.bits) {
        uint32_t color = (uint32_t(uint8_t(r * 255)) << 24) |
                         (uint32_t(uint8_t(g * 255)) << 16) |
                         (uint32_t(uint8_t(b * 255)) << 8) | 0xff;
        auto* p = static_cast<uint32_t*>(buffer.bits);
        for (uint32_t y = 0; y < buffer.height; ++y) {
            std::memset(p + size_t(y) * buffer.stride, color, size_t(buffer.stride) * sizeof(uint32_t));
        }
    }
    ANativeWindow_unlockAndPost(window);
}

struct AndroidState {
    obsidian::game::GameClient client;
    ANativeWindow* window = nullptr;
    AAssetManager* assets = nullptr;
    std::mutex mutex;
    bool surfaceReady = false;
    uint32_t width = 1280, height = 720;
    bool running = true;
    bool connected = false;
    std::string host;
    uint16_t port = 19132;
    std::string user;
};

AndroidState g_state;

void ensureClient() {
    if (g_state.client.init(g_state.width, g_state.height,
                            obsidian::render::SurfaceKind::Android, g_state.window)) {
        LOGI("GameClient initialized");
    }
}

void requestConnect() {
    obsidian::game::ServerConfig cfg{g_state.host, int(g_state.port), g_state.user};
    g_state.client.connect(cfg);
    g_state.connected = true;
}

void frameCallback(long, void*) {
    AChoreographer_postFrameCallback(AChoreographer_getInstance(), frameCallback, nullptr);
    auto now = std::chrono::steady_clock::now();
    static std::chrono::steady_clock::time_point last = now;
    float dt = float(std::chrono::duration<float>(now - last).count());
    last = now;
    if (dt > 0.25f) dt = 0.25f;
    if (!g_state.running) return;
    g_state.client.update(dt);
    if (g_state.client.headless()) {
        // Vulkan unavailable: clear to the sky color so the screen is not
        // pure black. The actual Vulkan error is in logcat (Log routes there).
        clearWindow(g_state.window, 0.56f, 0.72f, 0.92f);
        return;
    }
    g_state.client.render();
}

} // namespace

// ----------------------------------------------------------------- activity

extern "C" JNIEXPORT void ANativeActivity_onCreate(ANativeActivity* activity, void* savedState,
                                                   size_t savedStateSize) {
    LOGI("Obsidian onCreate");
    g_state.assets = activity->assetManager;
    obsidian::ui::Resources::setAssetManager(g_state.assets);
    g_state.running = true;

    // Parse intent extras if present (host/port/user).
    if (savedStateSize) {
        (void)savedState;
    }

    // The ANativeWindow is delivered asynchronously via onNativeWindowCreated.
    requestConnect();

    AChoreographer_postFrameCallback(AChoreographer_getInstance(), frameCallback, nullptr);
}

extern "C" JNIEXPORT void ANativeActivity_onNativeWindowCreated(ANativeActivity*, ANativeWindow* window) {
    if (window && !g_state.window) {
        g_state.window = window;
        LOGI("Obsidian window created");
        ensureClient();
    }
}

extern "C" JNIEXPORT void ANativeActivity_onNativeWindowRedrawNeeded(ANativeActivity*, ANativeWindow*) {
    if (g_state.client.headless()) {
        clearWindow(g_state.window, 0.56f, 0.72f, 0.92f);
        return;
    }
    g_state.client.render();
}

extern "C" JNIEXPORT void ANativeActivity_onStart(ANativeActivity*) {
    LOGI("Obsidian onStart");
}

extern "C" JNIEXPORT void ANativeActivity_onResume(ANativeActivity*) {
    LOGI("Obsidian onResume");
}

extern "C" JNIEXPORT void ANativeActivity_onSaveInstanceState(ANativeActivity* activity,
                                                               const void** outState,
                                                               size_t* outStateSize) {
    LOGI("Obsidian onSaveInstanceState");
    *outState = nullptr;
    *outStateSize = 0;
}

extern "C" JNIEXPORT void ANativeActivity_onPause(ANativeActivity*) {
    LOGI("Obsidian onPause");
}

extern "C" JNIEXPORT void ANativeActivity_onStop(ANativeActivity*) {
    LOGI("Obsidian onStop");
}

extern "C" JNIEXPORT void ANativeActivity_onDestroy(ANativeActivity* activity) {
    LOGI("Obsidian onDestroy");
    g_state.running = false;
    g_state.client.shutdown();
    if (g_state.window) { ANativeWindow_release(g_state.window); g_state.window = nullptr; }
}

extern "C" JNIEXPORT void ANativeActivity_onWindowFocusChanged(ANativeActivity*, int hasFocus) {
    LOGI("Obsidian window focus changed: %d", hasFocus);
}

extern "C" JNIEXPORT void ANativeActivity_onNativeTouch(ANativeActivity* activity,
                                                        uint32_t pointerCount,
                                                        AInputEvent* event) {
    if (!g_state.running) return;
    int32_t action = AMotionEvent_getAction(event);
    uint32_t count = AMotionEvent_getPointerCount(event);
    for (uint32_t i = 0; i < count && i < pointerCount; ++i) {
        float x = AMotionEvent_getX(event, i);
        float y = AMotionEvent_getY(event, i);
        switch (action) {
        case AMOTION_EVENT_ACTION_DOWN:
        case AMOTION_EVENT_ACTION_POINTER_DOWN:
            g_state.client.onPointerDown(x, y);
            break;
        case AMOTION_EVENT_ACTION_MOVE:
            g_state.client.onPointerMove(x, y);
            break;
        case AMOTION_EVENT_ACTION_UP:
        case AMOTION_EVENT_ACTION_POINTER_UP:
        case AMOTION_EVENT_ACTION_CANCEL:
            g_state.client.onPointerUp(x, y);
            break;
        default:
            break;
        }
    }
}

extern "C" JNIEXPORT void ANativeActivity_onNativeKey(ANativeActivity* activity,
                                                      int32_t keyCode,
                                                      AInputEvent* event) {
    if (!g_state.running) return;
    int action = (event && AKeyEvent_getAction(event) == AKEY_EVENT_ACTION_DOWN) ? 1 : 0;
    g_state.client.onKey(keyCode, action);
}

extern "C" JNIEXPORT jint JNI_OnLoad(JavaVM*, void*) {
    LOGI("Obsidian JNI_OnLoad");
    obsidian::Log::setLevel(obsidian::LogLevel::Info);
    return JNI_VERSION_1_6;
}
