// =============================================================================
// OBSIDIAN - Minimal PNG decoder (8-bit RGBA, non-interlaced)
// -----------------------------------------------------------------------------
// Self-contained decoder for PNG images used by resource packs. Supports
// filter types 0-4 (None/Sub/Up/Average/Paeth) and zlib-compressed IDAT
// streams (decompressed with the native inflate engine). Colour type 6
// (RGBA, 8-bit) and 2 (RGB, 8-bit) are supported; bit depth 8 only.
// =============================================================================
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace obsidian::resources {

struct PngImage {
    int width = 0;
    int height = 0;
    bool hasAlpha = false;
    std::vector<uint8_t> pixels; // RGBA, row-major

    bool valid() const { return width > 0 && height > 0 && !pixels.empty(); }
};

// Decode a PNG byte stream. Returns false on malformed input.
bool png_decode(const uint8_t* data, size_t size, PngImage& out);

} // namespace obsidian::resources
