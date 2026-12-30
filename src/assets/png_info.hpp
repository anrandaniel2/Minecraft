#pragma once
// PNG header inspection (signature + IHDR) without decoding pixels.
// The atlas packer needs tile dimensions; full decode belongs to the
// texture upload layer (stb-style decoder behind the build options).
#include <cstdint>
#include <optional>

namespace obsidian {

struct PngInfo {
    uint32_t width = 0, height = 0;
    uint8_t bit_depth = 0, colour_type = 0;
};

inline std::optional<PngInfo> read_png_info(const uint8_t* data, size_t size) {
    static constexpr uint8_t kSignature[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (size < 8 + 4 + 4 + 13) return std::nullopt;
    for (int i = 0; i < 8; ++i)
        if (data[i] != kSignature[i]) return std::nullopt;
    // First chunk must be IHDR: length(4 BE) type(4) payload(13).
    auto be32 = [&](size_t off) {
        return (static_cast<uint32_t>(data[off]) << 24) |
               (static_cast<uint32_t>(data[off + 1]) << 16) |
               (static_cast<uint32_t>(data[off + 2]) << 8) |
               static_cast<uint32_t>(data[off + 3]);
    };
    if (be32(8) != 13) return std::nullopt;
    if (data[12] != 'I' || data[13] != 'H' || data[14] != 'D' || data[15] != 'R')
        return std::nullopt;
    PngInfo info;
    info.width = be32(16);
    info.height = be32(20);
    info.bit_depth = data[24];
    info.colour_type = data[25];
    if (info.width == 0 || info.height == 0) return std::nullopt;
    return info;
}

} // namespace obsidian
