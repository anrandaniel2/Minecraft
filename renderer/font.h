#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace obsidian {

// Original 5x7 pixel glyphs. Each row uses the low five bits, left to right.
std::array<std::uint8_t, 7> glyph_rows(char character);
float text_width(const std::string& text, float scale = 1.0f);

} // namespace obsidian
