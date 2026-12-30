// =============================================================================
// OBSIDIAN - Terrain vertex format & mesh buffers
// -----------------------------------------------------------------------------
// CPU-side representation of meshed terrain, laid out for direct GPU upload
// once the renderer backend is active (Milestone 3 GPU pass). 28 bytes/vertex:
//   pos(3xf32) uv(2xf32) color(4xu8) light(u8: sky<<4|block) face(u8)
// Vertices are section-local; the draw transform places them in world space.
// =============================================================================
#pragma once

#include <cstdint>
#include <vector>
#include <cstring>

namespace obsidian::world {

// Bedrock face order: 0=down(-Y) 1=up(+Y) 2=north(-Z) 3=south(+Z) 4=west(-X) 5=east(+X)
enum Face : uint8_t {
    FACE_DOWN = 0, FACE_UP = 1, FACE_NORTH = 2,
    FACE_SOUTH = 3, FACE_WEST = 4, FACE_EAST = 5, FACE_COUNT = 6
};

// Render buckets. Opaque draws first with depth write; cutout uses alpha test;
// translucent blends after everything else, sorted back-to-front per chunk.
enum class MeshLayer : uint8_t { Opaque = 0, Cutout = 1, Translucent = 2, Count = 3 };

struct TerrainVertex {
    float x, y, z;
    float u, v;
    uint8_t r, g, b, a;
    uint8_t light;   // (skyLight << 4) | blockLight
    uint8_t face;
    uint8_t pad[2];
};
static_assert(sizeof(TerrainVertex) == 28, "TerrainVertex must stay 28 bytes");

// A meshed section: separate vertex/index buffers per render layer.
struct SectionMesh {
    std::vector<TerrainVertex> vertices[(int)MeshLayer::Count];
    std::vector<uint32_t> indices[(int)MeshLayer::Count];

    bool empty() const {
        for (int i = 0; i < (int)MeshLayer::Count; ++i)
            if (!indices[i].empty()) return false;
        return true;
    }
    size_t triangle_count() const {
        size_t t = 0;
        for (int i = 0; i < (int)MeshLayer::Count; ++i) t += indices[i].size() / 3;
        return t;
    }
};

// Accumulates quads into a SectionMesh, expanding each quad into 4 vertices +
// 6 indices with outward-facing (CCW) winding. Quad corners must already be
// ordered so that (v1-v0)x(v2-v0) points outward.
class MeshBuilder {
public:
    explicit MeshBuilder(SectionMesh& out) : out_(out) {}

    // light: (sky<<4)|block. uv rect in atlas space. tint in 0..255 rgb.
    void add_quad(MeshLayer layer, const float corners[4][3],
                  float u0, float v0, float u1, float v1,
                  uint8_t face, uint8_t light,
                  uint8_t r = 255, uint8_t g = 255, uint8_t b = 255) {
        auto& verts = out_.vertices[(int)layer];
        auto& idx = out_.indices[(int)layer];
        uint32_t base = (uint32_t)verts.size();
        const float uv[4][2] = {{u0, v1}, {u1, v1}, {u1, v0}, {u0, v0}};
        for (int i = 0; i < 4; ++i) {
            TerrainVertex v;
            std::memset(&v, 0, sizeof(v));
            v.x = corners[i][0]; v.y = corners[i][1]; v.z = corners[i][2];
            v.u = uv[i][0]; v.v = uv[i][1];
            v.r = r; v.g = g; v.b = b; v.a = 255;
            v.light = light;
            v.face = face;
            verts.push_back(v);
        }
        idx.push_back(base + 0); idx.push_back(base + 1); idx.push_back(base + 2);
        idx.push_back(base + 0); idx.push_back(base + 2); idx.push_back(base + 3);
    }

    SectionMesh& mesh() { return out_; }

private:
    SectionMesh& out_;
};

} // namespace obsidian::world
