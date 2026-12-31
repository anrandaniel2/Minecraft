#include "render/ChunkMesher.h"

#include <array>
#include <cmath>

namespace obsidian::render {
namespace {

struct FaceDef {
    int dx, dy, dz;
    int corners[4][3];
    float shade;
    int faceIndex; // 0 bottom, 1 top, 2 side
};

constexpr FaceDef kFaces[6] = {
    { 0,  1,  0, {{0,1,0},{0,1,1},{1,1,1},{1,1,0}}, 1.00f, 1}, // +Y top
    { 0, -1,  0, {{0,0,1},{0,0,0},{1,0,0},{1,0,1}}, 0.50f, 0}, // -Y bottom
    { 1,  0,  0, {{1,0,1},{1,0,0},{1,1,0},{1,1,1}}, 0.62f, 2}, // +X east
    {-1,  0,  0, {{0,0,0},{0,0,1},{0,1,1},{0,1,0}}, 0.62f, 2}, // -X west
    { 0,  0,  1, {{1,0,1},{0,0,1},{0,1,1},{1,1,1}}, 0.80f, 2}, // +Z south
    { 0,  0, -1, {{0,0,0},{1,0,0},{1,1,0},{0,1,0}}, 0.80f, 2}, // -Z north
};

inline uint32_t blockWorld(const world::World::Neighborhood& nb, int wx, int wy, int wz) {
    int cx = wx >> 4, cz = wz >> 4;
    const world::Chunk* c = nb.center.get();
    if (cx != nb.center->x || cz != nb.center->z) {
        if (cx == nb.center->x - 1 && cz == nb.center->z) c = nb.west.get();
        else if (cx == nb.center->x + 1 && cz == nb.center->z) c = nb.east.get();
        else if (cx == nb.center->x && cz == nb.center->z - 1) c = nb.north.get();
        else if (cx == nb.center->x && cz == nb.center->z + 1) c = nb.south.get();
        else return 0;
    }
    if (!c) return 0;
    int sy = wy >> 4;
    if (sy < c->minSubChunkY || size_t(sy - c->minSubChunkY) >= c->subChunks.size()) return 0;
    const world::SubChunk* sc = c->subChunkAt(sy);
    return sc ? sc->block(uint8_t(wx & 15), uint8_t(wy & 15), uint8_t(wz & 15)) : 0;
}

inline bool culls(const world::BlockInfo& neighbor, const world::BlockInfo& self) {
    if (neighbor.shape == world::BlockShape::Air) return false;
    if (neighbor.shape == world::BlockShape::Liquid && self.shape == world::BlockShape::Liquid) return true;
    return neighbor.opaque && neighbor.shape != world::BlockShape::Glass;
}

inline float shadeByte(uint8_t v) {
    float f = v / 15.0f;
    return std::max(0.12f, f * f * 0.92f + 0.08f);
}

void pushQuad(std::vector<Vertex>& out, const Vertex v[4]) {
    // Two triangles: 0,1,2 and 0,2,3
    out.push_back(v[0]); out.push_back(v[1]); out.push_back(v[2]);
    out.push_back(v[0]); out.push_back(v[2]); out.push_back(v[3]);
}

struct BoxBounds { float x0, y0, z0, x1, y1, z1; };

BoxBounds shapeBounds(world::BlockShape shape, const nbt::Value& states) {
    BoxBounds b{0, 0, 0, 1, 1, 1};
    switch (shape) {
    case world::BlockShape::SlabLower: b.y1 = 0.5f; break;
    case world::BlockShape::SlabUpper: b.y0 = 0.5f; break;
    case world::BlockShape::Liquid: b.y1 = 0.875f; break;
    case world::BlockShape::Cactus: b.x0 = b.z0 = 0.0625f; b.x1 = b.z1 = 0.9375f; break;
    case world::BlockShape::PressurePlate: b.y1 = 0.0625f; break;
    case world::BlockShape::Button: b.y1 = 0.25f; b.x0 = b.z0 = 0.25f; b.x1 = b.z1 = 0.75f; break;
    case world::BlockShape::Stairs: {
        std::string dir = states.is_object() && states.contains("minecraft:weirdo_direction")
            ? states.at("minecraft:weirdo_direction").get<std::string>() : "0";
        b.y1 = 0.5f;
        (void)dir;
        break;
    }
    case world::BlockShape::Fence: b.x0 = b.z0 = 0.3125f; b.x1 = b.z1 = 0.6875f; b.y1 = 0.875f; break;
    case world::BlockShape::Torch: b.x0 = b.z0 = 0.4375f; b.x1 = b.z1 = 0.5625f; b.y1 = 0.625f; break;
    default: break;
    }
    return b;
}

} // namespace

void ChunkMesher::build(const world::World::Neighborhood& nb,
                        const world::LightData* light,
                        const world::BlockRegistry& registry,
                        const Atlas& atlas,
                        MeshData& out) {
    out = MeshData{};
    if (!nb.center) return;
    out.x = nb.center->x;
    out.z = nb.center->z;
    out.revision = 0;
    const world::Chunk& c = *nb.center;
    uint32_t air = registry.airRuntimeId();
    int baseY = c.minSubChunkY * 16;
    int totalY = int(c.subChunks.size()) * 16;
    int wx0 = c.x * 16, wz0 = c.z * 16;

    for (int sy = 0; sy < int(c.subChunks.size()); ++sy) {
        const world::SubChunk* sc = c.subChunks[sy].get();
        if (!sc) continue;
        for (int lx = 0; lx < 16; ++lx) {
            for (int lz = 0; lz < 16; ++lz) {
                for (int ly = 0; ly < 16; ++ly) {
                    uint32_t runtime = sc->block(uint8_t(lx), uint8_t(ly), uint8_t(lz));
                    if (runtime == air) continue;
                    const world::BlockInfo& self = registry.info(runtime);
                    if (self.shape == world::BlockShape::Air) continue;
                    int wy = baseY + sy * 16 + ly;
                    int wx = wx0 + lx, wz = wz0 + lz;
                    BoxBounds box = shapeBounds(self.shape, self.states);

                    if (self.shape == world::BlockShape::Cross) {
                        std::vector<Vertex>& dst = self.cutout ? out.cutout : out.opaque;
                        uint16_t tile = atlas.tile(textureNameFor(self.name, 1));
                        TileUV uv = atlas.uv(tile);
                        uint8_t sl = light ? light->getSky(lx, wy, lz) : 15;
                        uint8_t bl = light ? light->getBlock(lx, wy, lz) : 0;
                        uint8_t ao = 255;
                        for (int diag = 0; diag < 2; ++diag) {
                            Vertex q[4];
                            float a = diag == 0 ? 0.15f : 0.85f;
                            float b = diag == 0 ? 0.85f : 0.15f;
                            float corners[4][3] = {
                                {a, 0, a}, {b, 0, b}, {b, 1, b}, {a, 1, a}
                            };
                            float uvs[4][2] = {{uv.u0, uv.v1}, {uv.u1, uv.v1}, {uv.u1, uv.v0}, {uv.u0, uv.v0}};
                            for (int i = 0; i < 4; ++i) {
                                q[i] = {wx + corners[i][0], float(wy) + corners[i][1], wz + corners[i][2],
                                        a - b, 0.0f, b - a, uvs[i][0], uvs[i][1], sl, bl, ao, 0};
                            }
                            pushQuad(dst, q);
                        }
                        continue;
                    }

                    std::vector<Vertex>& dst = self.renderLayer == 2 ? out.translucent :
                                               self.renderLayer == 1 ? out.cutout : out.opaque;
                    for (int f = 0; f < 6; ++f) {
                        const FaceDef& fd = kFaces[f];
                        const world::BlockInfo& nbInfo = registry.info(blockWorld(nb, wx + fd.dx, wy + fd.dy, wz + fd.dz));
                        if (culls(nbInfo, self)) {
                            // Slabs of the same type can still show their exposed half faces.
                            if (!(self.shape == world::BlockShape::SlabUpper && nbInfo.shape == world::BlockShape::SlabLower) &&
                                !(self.shape == world::BlockShape::SlabLower && nbInfo.shape == world::BlockShape::SlabUpper)) continue;
                        }
                        uint16_t tile = atlas.tile(textureNameFor(self.name, fd.faceIndex));
                        TileUV uv = atlas.uv(tile);
                        float uvs[4][2] = {{uv.u0, uv.v1}, {uv.u1, uv.v1}, {uv.u1, uv.v0}, {uv.u0, uv.v0}};
                        Vertex q[4];
                        uint8_t sLight = light ? light->getSky(lx + fd.dx, wy + fd.dy, lz + fd.dz) : 15;
                        uint8_t bLight = light ? light->getBlock(lx + fd.dx, wy + fd.dy, lz + fd.dz) : 0;
                        if (sLight == 0 && bLight == 0) { sLight = light ? light->getSky(lx, wy, lz) : 15; }
                        for (int i = 0; i < 4; ++i) {
                            auto [cx, cy, cz] = fd.corners[i];
                            float px = cx ? box.x1 : box.x0;
                            float py = cy ? box.y1 : box.y0;
                            float pz = cz ? box.z1 : box.z0;
                            // Ambient occlusion: sample side1, side2, corner around the vertex.
                            int aoLevel = 3;
                            if (f >= 2) { // horizontal faces
                                int sx = fd.dx, sz = fd.dz;
                                int side1 = cx ? sx : -sx;
                                int side2 = cz ? sz : -sz;
                                const auto& i1 = registry.info(blockWorld(nb, wx + side1, wy, wz));
                                const auto& i2 = registry.info(blockWorld(nb, wx, wy, wz + side2));
                                const auto& ic = registry.info(blockWorld(nb, wx + side1, wy, wz + side2));
                                int occ = (i1.opaque ? 1 : 0) + (i2.opaque ? 1 : 0);
                                if (occ == 2 || ic.opaque) aoLevel = 0;
                                else aoLevel = 3 - occ;
                            }
                            uint8_t aoByte = uint8_t(140 + aoLevel * 38); // 140..254
                            float shade = fd.shade * (0.72f + 0.28f * (aoLevel / 3.0f));
                            q[i] = {wx + px, float(wy) + py, wz + pz,
                                    float(fd.dx), float(fd.dy), float(fd.dz),
                                    uvs[i][0], uvs[i][1],
                                    uint8_t(std::min(255.f, shadeByte(sLight) * shade * 255)),
                                    uint8_t(std::min(255.f, shadeByte(bLight) * 255)),
                                    aoByte, 0};
                        }
                        if (f == 0 || f == 1) {
                            // Winding flip for +Y / -Y to face outward with CCW front faces.
                            std::swap(q[1], q[3]);
                        }
                        pushQuad(dst, q);
                    }
                }
            }
        }
    }
    (void)totalY;
}

} // namespace obsidian::render
