// OBSIDIAN - Section mesher implementation.
#include "world/meshing/section_mesher.h"
#include "world/meshing/block_geometry.h"
#include "world/blocks/block_registry.h"
#include "world/chunks/block_coords.h"

#include <cmath>

namespace obsidian::world {
namespace {

// Section-local Y offset: world Y of local y==0 for this section index.
inline int section_origin_y(int sectionIdx) {
    return (sectionIdx + MIN_SECTION_Y) * 16;
}

} // namespace

void SectionMesher::resolve_tint(uint32_t biomeId, TintKind kind,
                                 uint8_t& r, uint8_t& g, uint8_t& b) const {
    if (kind == TintKind::None) { r = g = b = 255; return; }
    const BiomeDef& biome = BiomeRegistry::instance().byIdOrPlains(biomeId);
    uint32_t color = biome.grassColor;
    if (kind == TintKind::Foliage) color = biome.foliageColor;
    if (kind == TintKind::Water) color = biome.waterColor;
    r = (uint8_t)((color >> 16) & 0xFF);
    g = (uint8_t)((color >> 8) & 0xFF);
    b = (uint8_t)(color & 0xFF);
}

MeshStats SectionMesher::mesh_section(int cx, int cz, int sectionIdx, SectionMesh& mesh) {
    MeshStats stats{};
    for (int i = 0; i < (int)MeshLayer::Count; ++i) {
        mesh.vertices[i].clear();
        mesh.vertices[i].reserve(2048);
        mesh.indices[i].clear();
    }
    auto& reg = BlockRegistry::instance();
    MeshBuilder builder(mesh);

    const int bx = cx * 16;
    const int bz = cz * 16;
    const int by = section_origin_y(sectionIdx);

    for (int ly = 0; ly < 16; ++ly) {
        for (int lz = 0; lz < 16; ++lz) {
            for (int lx = 0; lx < 16; ++lx) {
                const int wx = bx + lx, wy = by + ly, wz = bz + lz;
                const uint32_t id = view_.block(wx, wy, wz);
                const BlockDef* def = reg.byId(id);
                if (!def || !def->renderable) continue;

                // Biome tint sampled at this cell.
                const uint32_t biomeId = view_.biome(wx, wy, wz);
                uint8_t tr = 255, tg = 255, tb = 255;
                resolve_tint(biomeId, def->tint, tr, tg, tb);

                if (def->shape == RenderShape::Cross) {
                    // X-shaped plant: two diagonal quads, each double-sided,
                    // lit by the block's own cell.
                    uint8_t light = (uint8_t)((view_.sky_light(wx, wy, wz) << 4) |
                                              view_.block_light(wx, wy, wz));
                    MeshLayer layer = MeshLayer::Cutout;
                    static const float quads[2][4][3] = {
                        {{0,0,0},{1,0,1},{1,1,1},{0,1,0}},
                        {{1,0,0},{0,0,1},{0,1,1},{1,1,0}},
                    };
                    for (int q = 0; q < 2; ++q) {
                        float fwd[4][3], rev[4][3];
                        for (int i = 0; i < 4; ++i) {
                            fwd[i][0] = wx - bx + quads[q][i][0];
                            fwd[i][1] = wy - by + quads[q][i][1];
                            fwd[i][2] = wz - bz + quads[q][i][2];
                            rev[3 - i][0] = fwd[i][0];
                            rev[3 - i][1] = fwd[i][1];
                            rev[3 - i][2] = fwd[i][2];
                        }
                        builder.add_quad(layer, fwd, 0, 0, 1, 1, FACE_UP, light, tr, tg, tb);
                        builder.add_quad(layer, rev, 0, 0, 1, 1, FACE_UP, light, tr, tg, tb);
                        stats.quads[(int)layer] += 2;
                    }
                    continue;
                }

                if (def->liquid) {
                    // Fluid: shape against same-liquid neighbors; surface drops
                    // to 14/16 when exposed above.
                    bool sameAbove =
                        view_.block(wx, wy + 1, wz) == id;
                    float top = liquid_surface_height(*def, sameAbove);
                    MeshLayer layer = MeshLayer::Translucent;
                    for (int f = 0; f < FACE_COUNT; ++f) {
                        const int nx = wx + (int)kFaceNormals[f][0];
                        const int ny = wy + (int)kFaceNormals[f][1];
                        const int nz = wz + (int)kFaceNormals[f][2];
                        const uint32_t nid = view_.block(nx, ny, nz);
                        const BlockDef* nd = reg.byId(nid);
                        if (!should_draw_face(*def, id, nd, nid)) continue;
                        float corners[4][3];
                        for (int i = 0; i < 4; ++i) {
                            corners[i][0] = wx - bx + kFaceCorners[f][i][0];
                            corners[i][1] = wy - by + kFaceCorners[f][i][1] * top;
                            corners[i][2] = wz - bz + kFaceCorners[f][i][2];
                        }
                        uint8_t fl = (uint8_t)((view_.sky_light(nx, ny, nz) << 4) |
                                               view_.block_light(nx, ny, nz));
                        builder.add_quad(layer, corners, 0, 0, 1, 1, (uint8_t)f, fl, tr, tg, tb);
                        ++stats.quads[(int)layer];
                    }
                    continue;
                }

                // Regular cube (opaque, transparent, cutout).
                MeshLayer layer = def->transparency == Transparency::Opaque
                                      ? MeshLayer::Opaque
                                      : (def->transparency == Transparency::Cutout
                                             ? MeshLayer::Cutout
                                             : MeshLayer::Translucent);
                for (int f = 0; f < FACE_COUNT; ++f) {
                    const int nx = wx + (int)kFaceNormals[f][0];
                    const int ny = wy + (int)kFaceNormals[f][1];
                    const int nz = wz + (int)kFaceNormals[f][2];
                    const uint32_t nid = view_.block(nx, ny, nz);
                    const BlockDef* nd = reg.byId(nid);
                    if (!should_draw_face(*def, id, nd, nid)) continue;
                    float corners[4][3];
                    for (int i = 0; i < 4; ++i) {
                        corners[i][0] = wx - bx + kFaceCorners[f][i][0];
                        corners[i][1] = wy - by + kFaceCorners[f][i][1];
                        corners[i][2] = wz - bz + kFaceCorners[f][i][2];
                    }
                    uint8_t fl = (uint8_t)((view_.sky_light(nx, ny, nz) << 4) |
                                           view_.block_light(nx, ny, nz));
                    builder.add_quad(layer, corners, 0, 0, 1, 1, (uint8_t)f, fl, tr, tg, tb);
                    ++stats.quads[(int)layer];
                }

                // Waterlogged overlay: standing water surface inside the block.
                if (view_.waterlogged(wx, wy, wz)) {
                    float top = liquid_surface_height(
                        reg.byIdOrAir(reg.runtimeId("minecraft:water")),
                        view_.block(wx, wy + 1, wz) == reg.runtimeId("minecraft:water"));
                    uint8_t waterTint[3];
                    resolve_tint(biomeId, TintKind::Water, waterTint[0], waterTint[1], waterTint[2]);
                    uint8_t light = (uint8_t)((view_.sky_light(wx, wy + 1, wz) << 4) |
                                              view_.block_light(wx, wy + 1, wz));
                    float corners[4][3] = {
                        {wx - bx + 0.f, wy - by + top, wz - bz + 1.f},
                        {wx - bx + 1.f, wy - by + top, wz - bz + 1.f},
                        {wx - bx + 1.f, wy - by + top, wz - bz + 0.f},
                        {wx - bx + 0.f, wy - by + top, wz - bz + 0.f},
                    };
                    // Up-facing surface (wind both ways via two quads is
                    // unnecessary: water is viewed from above/below through
                    // alpha; emit CCW up quad only).
                    builder.add_quad(MeshLayer::Translucent, corners, 0, 0, 1, 1,
                                  FACE_UP, light, waterTint[0], waterTint[1], waterTint[2]);
                    ++stats.quads[(int)MeshLayer::Translucent];
                }
            }
        }
    }
    return stats;
}

} // namespace obsidian::world
