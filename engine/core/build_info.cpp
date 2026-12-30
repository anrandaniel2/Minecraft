// OBSIDIAN - Build/version information.
// Provides a real translation unit for the core library so it always links,
// and exposes version metadata used by the diagnostics/about screens.
#include "engine/core/build_info.h"
#include <string>

namespace obsidian {

const char* version_string() {
    return OBSIDIAN_VERSION_STRING;
}

const char* build_channel() {
    return OBSIDIAN_BUILD_CHANNEL;
}

} // namespace obsidian
