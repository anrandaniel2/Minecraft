#include "renderer/image.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <vector>

namespace obsidian {
namespace {

std::uint32_t crc32(const std::uint8_t* data, std::size_t size) {
    std::uint32_t crc = 0xffffffffu;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

void put_u32(std::vector<std::uint8_t>& output, std::uint32_t value) {
    output.push_back(static_cast<std::uint8_t>(value >> 24));
    output.push_back(static_cast<std::uint8_t>(value >> 16));
    output.push_back(static_cast<std::uint8_t>(value >> 8));
    output.push_back(static_cast<std::uint8_t>(value));
}

// Writes a chunk without relying on host endianness.
bool write_chunk_checked(std::ofstream& output, const char type[4], const std::vector<std::uint8_t>& data) {
    const auto size = static_cast<std::uint32_t>(data.size());
    const std::array<std::uint8_t, 4> length{
        static_cast<std::uint8_t>(size >> 24), static_cast<std::uint8_t>(size >> 16),
        static_cast<std::uint8_t>(size >> 8), static_cast<std::uint8_t>(size)};
    output.write(reinterpret_cast<const char*>(length.data()), 4);
    output.write(type, 4);
    if (!data.empty()) output.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    std::vector<std::uint8_t> crc_input(type, type + 4);
    crc_input.insert(crc_input.end(), data.begin(), data.end());
    const auto crc = crc32(crc_input.data(), crc_input.size());
    const std::array<std::uint8_t, 4> crc_bytes{
        static_cast<std::uint8_t>(crc >> 24), static_cast<std::uint8_t>(crc >> 16),
        static_cast<std::uint8_t>(crc >> 8), static_cast<std::uint8_t>(crc)};
    output.write(reinterpret_cast<const char*>(crc_bytes.data()), 4);
    return static_cast<bool>(output);
}

} // namespace

bool write_png(const std::filesystem::path& path, int width, int height, const std::uint32_t* pixels) {
    if (width <= 0 || height <= 0 || !pixels) return false;
    std::vector<std::uint8_t> raw;
    raw.reserve(static_cast<std::size_t>(height) * (static_cast<std::size_t>(width) * 4 + 1));
    for (int y = 0; y < height; ++y) {
        raw.push_back(0); // PNG filter: None
        for (int x = 0; x < width; ++x) {
            const auto pixel = pixels[static_cast<std::size_t>(y) * width + x];
            raw.push_back(static_cast<std::uint8_t>(pixel));
            raw.push_back(static_cast<std::uint8_t>(pixel >> 8));
            raw.push_back(static_cast<std::uint8_t>(pixel >> 16));
            raw.push_back(static_cast<std::uint8_t>(pixel >> 24));
        }
    }
    // zlib stream with stored DEFLATE blocks. This keeps the host build dependency-free;
    // Vulkan texture upload can use the same RGBA bytes directly.
    std::vector<std::uint8_t> zlib{0x78, 0x01};
    std::size_t position = 0;
    do {
        const auto count = static_cast<std::uint16_t>(std::min<std::size_t>(65535, raw.size() - position));
        const bool final = position + count == raw.size();
        zlib.push_back(final ? 1 : 0);
        zlib.push_back(static_cast<std::uint8_t>(count));
        zlib.push_back(static_cast<std::uint8_t>(count >> 8));
        const auto inverse = static_cast<std::uint16_t>(~count);
        zlib.push_back(static_cast<std::uint8_t>(inverse));
        zlib.push_back(static_cast<std::uint8_t>(inverse >> 8));
        zlib.insert(zlib.end(), raw.begin() + static_cast<std::ptrdiff_t>(position),
                    raw.begin() + static_cast<std::ptrdiff_t>(position + count));
        position += count;
    } while (position < raw.size());
    std::uint32_t a = 1, b = 0;
    for (const auto byte : raw) {
        a = (a + byte) % 65521;
        b = (b + a) % 65521;
    }
    put_u32(zlib, (b << 16) | a);

    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) return false;
    const std::array<std::uint8_t, 8> signature{137, 80, 78, 71, 13, 10, 26, 10};
    output.write(reinterpret_cast<const char*>(signature.data()), signature.size());
    std::vector<std::uint8_t> ihdr;
    put_u32(ihdr, static_cast<std::uint32_t>(width));
    put_u32(ihdr, static_cast<std::uint32_t>(height));
    ihdr.insert(ihdr.end(), {8, 6, 0, 0, 0}); // RGBA8
    if (!write_chunk_checked(output, "IHDR", ihdr) || !write_chunk_checked(output, "IDAT", zlib) ||
        !write_chunk_checked(output, "IEND", {})) return false;
    output.flush();
    return static_cast<bool>(output);
}

} // namespace obsidian
