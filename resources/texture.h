#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace obsidian::resources {

struct Image {
    int width = 0;
    int height = 0;
    std::vector<std::uint32_t> pixels; // little-endian RGBA8
};

bool decode_png(const std::vector<std::uint8_t>& bytes, Image& image, std::string* error = nullptr);

} // namespace obsidian::resources
