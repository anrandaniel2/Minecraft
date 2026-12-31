#include "resources/texture.h"

#include "resources/compression.h"

#include <algorithm>
#include <array>
#include <cstring>

namespace obsidian::resources {
namespace {

std::uint32_t read_u32(const std::uint8_t* bytes) {
    return (static_cast<std::uint32_t>(bytes[0]) << 24) |
           (static_cast<std::uint32_t>(bytes[1]) << 16) |
           (static_cast<std::uint32_t>(bytes[2]) << 8) | bytes[3];
}

std::uint8_t paeth(std::uint8_t a, std::uint8_t b, std::uint8_t c) {
    const int p = static_cast<int>(a) + b - c;
    const int pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
    return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

} // namespace

bool decode_png(const std::vector<std::uint8_t>& bytes, Image& image, std::string* error) {
    image = {};
    static constexpr std::array<std::uint8_t, 8> signature{137, 80, 78, 71, 13, 10, 26, 10};
    if (bytes.size() < signature.size() || !std::equal(signature.begin(), signature.end(), bytes.begin())) {
        if (error) *error = "not a PNG file";
        return false;
    }
    std::size_t position = signature.size();
    std::uint32_t width = 0, height = 0;
    int color_type = -1, bit_depth = 0, interlace = 0;
    std::vector<std::uint8_t> compressed;
    bool header = false, ended = false;
    while (position + 12 <= bytes.size()) {
        const auto length = read_u32(bytes.data() + position);
        if (length > bytes.size() - position - 12) { if (error) *error = "truncated PNG chunk"; return false; }
        const auto* type = bytes.data() + position + 4;
        const auto* data = bytes.data() + position + 8;
        const auto crc = read_u32(data + length);
        if (crc32(type, length + 4) != crc) { if (error) *error = "PNG CRC mismatch"; return false; }
        if (std::memcmp(type, "IHDR", 4) == 0) {
            if (length != 13) { if (error) *error = "invalid PNG header"; return false; }
            width = read_u32(data);
            height = read_u32(data + 4);
            bit_depth = data[8];
            color_type = data[9];
            interlace = data[12];
            header = true;
        } else if (std::memcmp(type, "IDAT", 4) == 0) {
            compressed.insert(compressed.end(), data, data + length);
        } else if (std::memcmp(type, "IEND", 4) == 0) {
            ended = true;
            break;
        }
        position += length + 12;
    }
    if (!header || !ended || width == 0 || height == 0 || width > 4096 || height > 4096 ||
        bit_depth != 8 || interlace != 0) {
        if (error) *error = "unsupported or invalid PNG format";
        return false;
    }
    int channels = 0;
    if (color_type == 0) channels = 1;
    else if (color_type == 2) channels = 3;
    else if (color_type == 4) channels = 2;
    else if (color_type == 6) channels = 4;
    else { if (error) *error = "unsupported PNG color type"; return false; }
    const auto row_bytes = static_cast<std::size_t>(width) * channels;
    const auto expected = (row_bytes + 1) * height;
    std::vector<std::uint8_t> raw;
    if (!inflate_zlib(compressed, raw, expected, error) || raw.size() != expected) {
        if (error && error->empty()) *error = "invalid PNG image data";
        return false;
    }
    std::vector<std::uint8_t> unfiltered(row_bytes * height);
    for (std::size_t y = 0; y < height; ++y) {
        const auto filter = raw[y * (row_bytes + 1)];
        if (filter > 4) { if (error) *error = "invalid PNG filter"; return false; }
        for (std::size_t x = 0; x < row_bytes; ++x) {
            const auto value = raw[y * (row_bytes + 1) + 1 + x];
            const auto channel_count = static_cast<std::size_t>(channels);
            const auto left = x >= channel_count ? unfiltered[y * row_bytes + x - channel_count] : 0;
            const auto up = y > 0 ? unfiltered[(y - 1) * row_bytes + x] : 0;
            const auto upper_left = y > 0 && x >= channel_count
                                        ? unfiltered[(y - 1) * row_bytes + x - channel_count] : 0;
            std::uint8_t predictor = 0;
            if (filter == 1) predictor = left;
            else if (filter == 2) predictor = up;
            else if (filter == 3) predictor = static_cast<std::uint8_t>((static_cast<unsigned>(left) + up) / 2);
            else if (filter == 4) predictor = paeth(left, up, upper_left);
            unfiltered[y * row_bytes + x] = static_cast<std::uint8_t>(value + predictor);
        }
    }
    image.width = static_cast<int>(width);
    image.height = static_cast<int>(height);
    image.pixels.resize(static_cast<std::size_t>(width) * height);
    for (std::size_t i = 0; i < image.pixels.size(); ++i) {
        const auto* source = unfiltered.data() + i * channels;
        std::uint8_t r = 0, g = 0, b = 0, a = 255;
        if (color_type == 0) r = g = b = source[0];
        else if (color_type == 2) { r = source[0]; g = source[1]; b = source[2]; }
        else if (color_type == 4) { r = g = b = source[0]; a = source[1]; }
        else { r = source[0]; g = source[1]; b = source[2]; a = source[3]; }
        image.pixels[i] = static_cast<std::uint32_t>(r) | (static_cast<std::uint32_t>(g) << 8) |
                          (static_cast<std::uint32_t>(b) << 16) | (static_cast<std::uint32_t>(a) << 24);
    }
    return true;
}

} // namespace obsidian::resources
