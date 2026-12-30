#pragma once
// GPU vertex format shared by the CPU mesher and the Vulkan terrain
// pipeline. 32 bytes, laid out for a single interleaved buffer:
// position, atlas UV, packed ABGR tint * face shade, sky/block light
// nibbles, and the atlas tile id (resolved to a UV rect by the shader's
// tile table, or baked into UVs by the upload layer).
#include <cstdint>

namespace obsidian {

struct TerrainVertex {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float u = 0.0f, v = 0.0f;
    uint32_t colour = 0xFFFFFFFFu; // A<<24 | B<<16 | G<<8 | R (ABGR byte order in memory)
    uint16_t sky_light = 15;
    uint16_t block_light = 0;
    uint32_t tile = 0;
};
static_assert(sizeof(TerrainVertex) == 32, "terrain vertex format must stay 32 bytes");

// Face identifiers, order matches the reference meshing crate.
enum class Face : uint8_t { NegX = 0, PosX, NegY, PosY, NegZ, PosZ };
constexpr Face kAllFaces[6] = {Face::NegX, Face::PosX, Face::NegY,
                               Face::PosY, Face::NegZ, Face::PosZ};

inline uint8_t face_axis_index(Face f) { return static_cast<uint8_t>(f) / 2; }
inline bool face_is_negative(Face f) { return (static_cast<uint8_t>(f) & 1) == 0; }
// Directional offset of the neighbour cell across `face`.
inline void face_offset(Face f, int& dx, int& dy, int& dz) {
    dx = dy = dz = 0;
    switch (f) {
        case Face::NegX: dx = -1; break;
        case Face::PosX: dx = 1; break;
        case Face::NegY: dy = -1; break;
        case Face::PosY: dy = 1; break;
        case Face::NegZ: dz = -1; break;
        case Face::PosZ: dz = 1; break;
    }
}
// Vanilla-style directional shade multiplied into vertex colour.
inline float face_shade(Face f) {
    switch (f) {
        case Face::PosY: return 1.0f;
        case Face::NegY: return 0.5f;
        case Face::NegX:
        case Face::PosX: return 0.6f;
        case Face::NegZ:
        case Face::PosZ: return 0.8f;
    }
    return 1.0f;
}

inline uint32_t pack_abgr(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    return (static_cast<uint32_t>(a) << 24) | (static_cast<uint32_t>(b) << 16) |
           (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(r);
}
inline void unpack_abgr(uint32_t c, uint8_t& r, uint8_t& g, uint8_t& b, uint8_t& a) {
    r = static_cast<uint8_t>(c & 0xFF);
    g = static_cast<uint8_t>((c >> 8) & 0xFF);
    b = static_cast<uint8_t>((c >> 16) & 0xFF);
    a = static_cast<uint8_t>((c >> 24) & 0xFF);
}

} // namespace obsidian
