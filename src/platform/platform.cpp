#include "platform.hpp"

#include "../engine/core/log.hpp"

namespace obsidian {

std::unique_ptr<IPlatform> create_platform() {
#if defined(OBSIDIAN_HAS_SDL3)
    // Defined in platform_sdl.cpp (compiled only with SDL3).
    extern std::unique_ptr<IPlatform> create_sdl_platform();
    auto platform = create_sdl_platform();
    if (platform) return platform;
    LOG_WARN("SDL3 platform unavailable; falling back to headless platform");
#endif
    return std::make_unique<HeadlessPlatform>();
}

} // namespace obsidian
