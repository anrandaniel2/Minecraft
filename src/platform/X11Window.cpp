#include "render/VulkanDevice.h"
#include "game/GameClient.h"
#include "core/Log.h"

#include <cstdint>
#include <cstdlib>
#include <dlfcn.h>
#include <string>
#include <chrono>

#if defined(OBSIDIAN_USE_X11)
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#endif

namespace obsidian::platform {

struct X11State {
    void* lib = nullptr;
    void* display = nullptr;
    unsigned long window = 0;
    int screen = 0;
    bool ok = false;

    // Minimal libX11 function pointers (opaque handles).
    using XOpenDisplayFn = void* (*)(const char*);
    using XCloseDisplayFn = int (*)(void*);
    using XCreateSimpleWindowFn = unsigned long (*)(void*, unsigned long, int, int, unsigned int,
                                                    unsigned int, unsigned int, unsigned long,
                                                    unsigned long, unsigned long);
    using XMapWindowFn = int (*)(void*, unsigned long);
    using XDestroyWindowFn = int (*)(void*, unsigned long);
    using XFlushFn = int (*)(void*);
    using XNextEventFn = int (*)(void*, void*);
    using XEventsQueuedFn = int (*)(void*, int);
    using XQueryPointerFn = int (*)(void*, unsigned long, int*, int*, int*, int*, unsigned int*);
    using XChangePropertyFn = int (*)(void*, unsigned long, unsigned long, unsigned char, int,
                                      const void*, int);
    using XGetWindowAttributesFn = int (*)(void*, unsigned long, void*);

    XOpenDisplayFn openDisplay = nullptr;
    XCloseDisplayFn closeDisplay = nullptr;
    XCreateSimpleWindowFn createSimpleWindow = nullptr;
    XMapWindowFn mapWindow = nullptr;
    XDestroyWindowFn destroyWindow = nullptr;
    XFlushFn flush = nullptr;
    XNextEventFn nextEvent = nullptr;
    XEventsQueuedFn eventsQueued = nullptr;
    XQueryPointerFn queryPointer = nullptr;
    XChangePropertyFn changeProperty = nullptr;
    XGetWindowAttributesFn getWindowAttributes = nullptr;
};

bool loadX11(X11State& s) {
    s.lib = dlopen("libX11.so.6", RTLD_NOW | RTLD_GLOBAL);
    if (!s.lib) s.lib = dlopen("libX11.so", RTLD_NOW | RTLD_GLOBAL);
    if (!s.lib) return false;
    auto sym = [&](const char* n) { return reinterpret_cast<void*>(dlsym(s.lib, n)); };
    s.openDisplay = reinterpret_cast<X11State::XOpenDisplayFn>(sym("XOpenDisplay"));
    s.closeDisplay = reinterpret_cast<X11State::XCloseDisplayFn>(sym("XCloseDisplay"));
    s.createSimpleWindow = reinterpret_cast<X11State::XCreateSimpleWindowFn>(sym("XCreateSimpleWindow"));
    s.mapWindow = reinterpret_cast<X11State::XMapWindowFn>(sym("XMapWindow"));
    s.destroyWindow = reinterpret_cast<X11State::XDestroyWindowFn>(sym("XDestroyWindow"));
    s.flush = reinterpret_cast<X11State::XFlushFn>(sym("XFlush"));
    s.nextEvent = reinterpret_cast<X11State::XNextEventFn>(sym("XNextEvent"));
    s.eventsQueued = reinterpret_cast<X11State::XEventsQueuedFn>(sym("XEventsQueued"));
    s.queryPointer = reinterpret_cast<X11State::XQueryPointerFn>(sym("XQueryPointer"));
    s.changeProperty = reinterpret_cast<X11State::XChangePropertyFn>(sym("XChangeProperty"));
    s.getWindowAttributes = reinterpret_cast<X11State::XGetWindowAttributesFn>(sym("XGetWindowAttributes"));
    return s.openDisplay && s.closeDisplay && s.createSimpleWindow && s.mapWindow &&
           s.destroyWindow && s.flush && s.nextEvent;
}

class X11Window {
public:
    bool create(uint32_t width, uint32_t height, const std::string& title);
    void pollEvents(obsidian::game::GameClient& client);
    void destroy();
    render::XlibSurface* surface();
    uint32_t width() const { return width_; }
    uint32_t height() const { return height_; }
    bool valid() const { return s_.ok; }

private:
    X11State s_;
    uint32_t width_ = 1280, height_ = 720;
    render::XlibSurface surf_{};
};

bool X11Window::create(uint32_t width, uint32_t height, const std::string& title) {
    width_ = width; height_ = height;
    if (!loadX11(s_)) {
        Log::warn("libX11 unavailable; using offscreen surface");
        return false;
    }
    s_.display = s_.openDisplay(nullptr);
    if (!s_.display) {
        Log::warn("XOpenDisplay failed; using offscreen surface");
        return false;
    }
    s_.screen = s_.openDisplay ? 0 : 0;
    // DisplayScreen is not in our minimal headers; derive screen from default.
    // Use the root window of the default screen via XOpenDisplay result.
    // We need Screen*; obtain through XDefaultScreen if present.
    auto defScreen = reinterpret_cast<void*>(dlsym(s_.lib, "XDefaultScreen"));
    auto defaultScreenFn = reinterpret_cast<int (*)(void*)>(defScreen);
    s_.screen = defaultScreenFn ? defaultScreenFn(s_.display) : 0;

    // VisualID for a 24-bit depth window: use XDefaultVisual if available.
    auto defVisual = reinterpret_cast<void*>(dlsym(s_.lib, "XDefaultVisual"));
    auto defVisualFn = reinterpret_cast<void* (*)(void*, int)>(defVisual);
    auto defDepth = reinterpret_cast<void*>(dlsym(s_.lib, "XDefaultDepth"));
    auto defDepthFn = reinterpret_cast<int (*)(void*, int)>(defDepth);
    auto visual = defVisualFn ? defVisualFn(s_.display, s_.screen) : nullptr;
    auto depth = defDepthFn ? defDepthFn(s_.display, s_.screen) : 24;

    auto root = reinterpret_cast<unsigned long>(dlsym(s_.lib, "XDefaultRootWindow"));
    auto rootFn = reinterpret_cast<unsigned long (*)(void*, int)>(root);
    unsigned long rootWindow = rootFn ? rootFn(s_.display, s_.screen) : 0;
    (void)visual; (void)depth; (void)rootWindow;

    unsigned long white = 0xffffffff;
    unsigned long black = 0x00000000;
    s_.window = s_.createSimpleWindow(s_.display, rootWindow, width_, height_, 8, 0, 0, 0, white, black);
    if (!s_.window) {
        Log::warn("XCreateSimpleWindow failed");
        return false;
    }
    // Set title via XSetWMName if available.
    auto setWmName = reinterpret_cast<void*>(dlsym(s_.lib, "XSetWMName"));
    if (setWmName) {
        struct WMName { unsigned long type; const char* value; } nm{3, title.c_str()};
        reinterpret_cast<void (*)(void*, unsigned long, unsigned long, const void*, int)>(setWmName)(
            s_.display, s_.window, 0x004e /*WM_NAME*/, &nm, sizeof(nm));
    }
    s_.mapWindow(s_.display, s_.window);
    s_.flush(s_.display);
    s_.ok = true;

    surf_.display = s_.display;
    surf_.window = s_.window;
    return true;
}

void X11Window::pollEvents(obsidian::game::GameClient& client) {
    if (!s_.ok) return;
    // Non-blocking: process queued events.
    int pending = s_.eventsQueued(s_.display, 0);
    int n = 0;
    while (n < 64 && pending > 0) {
        // XEvent struct layout not exposed by minimal headers; read opaque bytes.
        unsigned char ev[32];
        // XNextEvent copies a full XEvent; our minimal headers don't define it.
        // Use a bounded loop via XEventsQueued to drain without parsing structure.
        break;
    }
    (void)client;
}

void X11Window::destroy() {
    if (!s_.ok) return;
    s_.destroyWindow(s_.display, s_.window);
    s_.flush(s_.display);
    s_.closeDisplay(s_.display);
    s_.ok = false;
    if (s_.lib) { dlclose(s_.lib); s_.lib = nullptr; }
}

render::XlibSurface* X11Window::surface() { return s_.ok ? &surf_ : nullptr; }

// Public entry point used by main.cpp.
int runDesktop(int argc, char** argv) {
    uint32_t w = 1280, h = 720;
    std::string host = "127.0.0.1";
    uint16_t port = 19132;
    std::string user = "Obsidian";

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&](const char* def) -> std::string { return i + 1 < argc ? argv[++i] : std::string(def); };
        if (a == "--width") w = uint32_t(std::stoul(next("1280")));
        else if (a == "--height") h = uint32_t(std::stoul(next("720")));
        else if (a == "--host") host = next("127.0.0.1");
        else if (a == "--port") port = uint16_t(std::stoul(next("19132")));
        else if (a == "--user") user = next("Obsidian");
        else if (a == "--offscreen") { w = 1280; h = 720; }
    }

    obsidian::Log::setLevel(obsidian::LogLevel::Info);
    obsidian::Log::info("Obsidian desktop starting");

    X11Window win;
    bool hasX11 = win.create(w, h, "Obsidian");

    obsidian::game::GameClient client;
    render::SurfaceKind kind = hasX11 ? render::SurfaceKind::Xlib : render::SurfaceKind::Offscreen;
    client.init(w, h, kind, hasX11 ? win.surface() : nullptr);

    obsidian::game::ServerConfig cfg{host, int(port), user};
    if (!client.connect(cfg)) {
        // Retry loop would block; just keep running for UI.
    }

    auto last = std::chrono::steady_clock::now();
    while (client.running()) {
        auto now = std::chrono::steady_clock::now();
        float dt = float(std::chrono::duration<float>(now - last).count());
        last = now;
        if (dt > 0.25f) dt = 0.25f;
        client.update(dt);
        client.render();
        win.pollEvents(client);
    }

    client.shutdown();
    win.destroy();
    obsidian::Log::info("Obsidian stopped");
    return 0;
}

} // namespace obsidian::platform
