#pragma once

#include <cstdint>
#include <filesystem>

namespace obsidian {

// Pixels use native little-endian RGBA8 packing: R in bits 0-7, A in bits 24-31.
bool write_png(const std::filesystem::path& path, int width, int height, const std::uint32_t* pixels);

} // namespace obsidian
