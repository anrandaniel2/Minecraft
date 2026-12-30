// OBSIDIAN - Minimal PNG decoder implementation.
#include "resources/png_image.h"

#include <cstdlib>
#include <cstring>

#include "engine/core/encoding/inflate.h"

namespace obsidian::resources {

using obsidian::encoding::zlib_decompress;

namespace {

// PNG signature.
bool png_signature(const uint8_t* data, size_t size) {
    static const uint8_t sig[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    return size >= 8 && std::memcmp(data, sig, 8) == 0;
}

uint32_t read_be32(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

uint8_t paeth(uint8_t a, uint8_t b, uint8_t c) {
    int p = a + b - c;
    int pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

} // namespace

bool png_decode(const uint8_t* data, size_t size, PngImage& out) {
    if (!png_signature(data, size)) return false;
    size_t pos = 8;

    // IHDR must come first.
    int width = 0, height = 0;
    int bitDepth = 0, colorType = 0;
    bool interlaced = false;
    bool haveIhdr = false;
    std::vector<uint8_t> idat;

    while (pos + 8 <= size) {
        uint32_t chunkLen = read_be32(data + pos);
        uint32_t chunkType = read_be32(data + pos + 4);
        size_t body = pos + 8;
        if (body + chunkLen + 4 > size) return false; // truncated
        const uint8_t* cbody = data + body;

        if (chunkType == 0x49484452 /* IHDR */) { // "IHDR"
            if (chunkLen < 13) return false;
            width = (int)read_be32(cbody);
            height = (int)read_be32(cbody + 4);
            bitDepth = cbody[8];
            colorType = cbody[9];
            interlaced = cbody[12] != 0;
            haveIhdr = true;
        } else if (chunkType == 0x49444154 /* IDAT */) {
            idat.insert(idat.end(), cbody, cbody + chunkLen);
        } else if (chunkType == 0x49454E44 /* IEND */) {
            break;
        }
        pos = body + chunkLen + 4; // skip data + CRC
    }

    if (!haveIhdr) return false;
    if (interlaced) return false;                 // non-interlaced only
    if (bitDepth != 8) return false;             // 8-bit only
    if (width <= 0 || height <= 0) return false;

    int channels = 0;
    bool hasAlpha = false;
    switch (colorType) {
        case 2: channels = 3; break; // RGB
        case 6: channels = 4; hasAlpha = true; break; // RGBA
        default: return false; // palette/grayscale unsupported here
    }
    out.width = width;
    out.height = height;
    out.hasAlpha = hasAlpha;

    std::vector<uint8_t> raw;
    if (!zlib_decompress(idat.data(), idat.size(), raw)) return false;

    size_t bpp = (size_t)channels;
    size_t rowLen = (size_t)width * channels;
    size_t stride = rowLen + 1; // +1 filter byte per row
    if (raw.size() < (size_t)height * stride) return false;

    out.pixels.assign(rowLen * (size_t)height, 0);
    std::vector<uint8_t> prevRow(rowLen, 0);
    for (int y = 0; y < height; ++y) {
        const uint8_t* rowRaw = raw.data() + (size_t)y * stride;
        uint8_t filter = rowRaw[0];
        uint8_t* row = out.pixels.data() + (size_t)y * rowLen;
        // Apply filter with access to the previous reconstructed row.
        for (size_t i = 0; i < rowLen; ++i) {
            uint8_t rawByte = rowRaw[1 + i];
            uint8_t left = i >= bpp ? row[i - bpp] : 0;
            uint8_t up = prevRow[i];
            uint8_t outByte = 0;
            switch (filter) {
                case 0: outByte = rawByte; break;
                case 1: outByte = rawByte + left; break;
                case 2: outByte = rawByte + up; break;
                case 3: outByte = rawByte + ((left + up) >> 1); break;
                case 4: outByte = rawByte + paeth(left, up,
                                                   i >= bpp ? prevRow[i - bpp] : 0);
                        break;
                default: return false;
            }
            row[i] = outByte;
        }
        prevRow.assign(row, row + rowLen);
    }
    return true;
}

} // namespace obsidian::resources
