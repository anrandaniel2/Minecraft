// OBSIDIAN - Build metadata header.
#pragma once

#define OBSIDIAN_VERSION_MAJOR 0
#define OBSIDIAN_VERSION_MINOR 1
#define OBSIDIAN_VERSION_PATCH 0
#define OBSIDIAN_VERSION_STRING "0.1.0"
#define OBSIDIAN_BUILD_CHANNEL "development"

namespace obsidian {
    const char* version_string();
    const char* build_channel();
}
