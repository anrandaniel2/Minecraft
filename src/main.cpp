// Obsidian - desktop entry point (X11 + Vulkan).
#include "core/Log.h"

namespace obsidian::platform {
// Declared in platform/X11Window.cpp
int runDesktop(int argc, char** argv);
}

int main(int argc, char** argv) {
    try {
        return obsidian::platform::runDesktop(argc, argv);
    } catch (const std::exception& e) {
        obsidian::Log::error(std::string("Fatal: ") + e.what());
        return 1;
    } catch (...) {
        obsidian::Log::error("Fatal: unknown exception");
        return 1;
    }
}
