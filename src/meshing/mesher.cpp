#include "mesher.hpp"

namespace obsidian {
namespace {

// Unit-cube face corners (CCW seen from outside). Each face lists four
// corners; UVs run (0,0),(1,0),(1,1),(0,1) along the listed order.
struct FaceCorners {
    Face face;
    float corner[4][3];
    // uv axes: which local axes u and v follow, and flips per face.
    int u_axis, v_axis;
    bool u_flip, v_flip;
};
constexpr FaceCorners kCubeFaces[6] = {
    {Face::NegX, {{0,0,1},{0,0,0},{0,1,0},{0,1,1}}, 2, 1, true, false},
    {Face::PosX, {{1,0,0},{1,0,1},{1,1,1},{1,1,0}}, 2, 1, false, false},
    {Face::NegY, {{0,0,1},{1,0,1},{1,0,0},{0,0,0}}, 0, 2, false, false},
    {Face::PosY, {{0,1,0},{1,1,0},{1,1,1},{0,1,1}}, 0, 2, false, true},
    {Face::NegZ, {{1,0,0},{0,0,0},{0,1,0},{1,1,0}}, 0, 1, true, false},
    {Face::PosZ, {{0,0,1},{1,0,1},{1,1,1},{0,1,1}}, 0, 1, false, false},
};

uint32_t shade_colour(uint32_t abgr, float shade) {
    uint8_t r, g, b, a;
    unpack_abgr(abgr, r, g, b, a);
    auto scale = [](uint8_t v, float s) {
        int out = static_cast<int>(v * s + 0.5f);
        return static_cast<uint8_t>(out > 255 ? 255 : out);
    };
    return pack_abgr(scale(r, shade), scale(g, shade), scale(b, shade), a);
}

uint32_t apply_tint_rgb(uint32_t abgr, uint32_t rgb) {
    // Biome tint multiplies the texture colour; with fallback colours the
    // tint replaces the channel scaling (preview/debug colours are grey-
    // neutral for tinted blocks in the builtin registry).
    uint8_t r, g, b, a;
    unpack_abgr(abgr, r, g, b, a);
    uint8_t tr = static_cast<uint8_t>((rgb >> 16) & 0xFF);
    uint8_t tg = static_cast<uint8_t>((rgb >> 8) & 0xFF);
    uint8_t tb = static_cast<uint8_t>(rgb & 0xFF);
    auto mul = [](uint8_t v, uint8_t t) {
        return static_cast<uint8_t>((static_cast<unsigned>(v) * t) / 255u);
    };
    return pack_abgr(mul(r, tr), mul(g, tg), mul(b, tb), a);
}

} // namespace

MeshOutput Mesher::mesh_section(const WorldSampler& world, IVec3 section_origin,
                                const MeshOptions& options) const {
    MeshOutput out;
    auto block_at = [&](int32_t x, int32_t y, int32_t z) { return world.block_at(x, y, z); };

    auto tint_for = [&](const BlockDef& def, int32_t wx, int32_t wy, int32_t wz) -> uint32_t {
        if (!tints_ || def.tint == TintKind::None) return def.default_colour;
        int kind = def.tint == TintKind::Grass ? 0 : def.tint == TintKind::Foliage ? 1 : 2;
        uint32_t biome = world.biome_at(wx, wy, wz);
        return apply_tint_rgb(def.default_colour, tints_->tint_rgb(biome, kind));
    };

    auto push_quad = [&](MeshStream& stream, const TerrainVertex quad[4], bool flip) {
        uint32_t base = static_cast<uint32_t>(stream.vertices.size());
        for (int i = 0; i < 4; ++i) {
            stream.vertices.push_back(quad[i]);
            const TerrainVertex& v = quad[i];
            if (!out.has_bounds) {
                out.bounds = {{v.x, v.y, v.z}, {v.x, v.y, v.z}};
                out.has_bounds = true;
            } else {
                out.bounds.min = out.bounds.min.component_min({v.x, v.y, v.z});
                out.bounds.max = out.bounds.max.component_max({v.x, v.y, v.z});
            }
        }
        if (!flip) {
            stream.indices.insert(stream.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
        } else {
            stream.indices.insert(stream.indices.end(), {base, base + 2, base + 1, base, base + 3, base + 2});
        }
    };

    for (int32_t ly = 0; ly < 16; ++ly) {
        for (int32_t lz = 0; lz < 16; ++lz) {
            for (int32_t lx = 0; lx < 16; ++lx) {
                int32_t wx = section_origin.x + lx;
                int32_t wy = section_origin.y + ly;
                int32_t wz = section_origin.z + lz;
                uint32_t id = block_at(wx, wy, wz);
                ++out.sampled_blocks;
                const BlockDef& def = registry_.def(id);
                if (id == registry_.air_id()) continue;
                if (def.solid) ++out.solid_blocks;

                auto light_of = [&](int32_t x, int32_t y, int32_t z, TerrainVertex& v) {
                    v.sky_light = world.sky_light_at(x, y, z);
                    v.block_light = world.block_light_at(x, y, z);
                };

                if (def.is_cross) {
                    // Two diagonal quads, emitted both windings (double-sided).
                    uint32_t colour = shade_colour(tint_for(def, wx, wy, wz), 1.0f);
                    uint32_t tile = def.tiles[static_cast<size_t>(Face::PosY)];
                    const float corners[2][4][3] = {
                        {{0, 0, 0}, {1, 0, 1}, {1, 1, 1}, {0, 1, 0}},
                        {{1, 0, 0}, {0, 0, 1}, {0, 1, 1}, {1, 1, 0}},
                    };
                    const float uvs[4][2] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
                    for (int set = 0; set < 2; ++set) {
                        TerrainVertex quad[4];
                        for (int i = 0; i < 4; ++i) {
                            TerrainVertex v;
                            v.x = static_cast<float>(wx) + corners[set][i][0];
                            v.y = static_cast<float>(wy) + corners[set][i][1];
                            v.z = static_cast<float>(wz) + corners[set][i][2];
                            v.u = uvs[i][0];
                            v.v = uvs[i][1];
                            v.colour = colour;
                            v.tile = tile;
                            light_of(wx, wy, wz, v);
                            quad[i] = v;
                        }
                        push_quad(def.opaque ? out.opaque : out.translucent, quad, false);
                        push_quad(def.opaque ? out.opaque : out.translucent, quad, true);
                    }
                    continue;
                }

                MeshStream& stream = def.liquid ? out.liquid
                                                  : (def.opaque ? out.opaque : out.translucent);
                uint32_t base_colour = tint_for(def, wx, wy, wz);

                // Neighbours (canonical ids + defs) for culling.
                uint32_t neighbour_id[6];
                for (Face f : kAllFaces) {
                    int dx, dy, dz;
                    face_offset(f, dx, dy, dz);
                    neighbour_id[static_cast<size_t>(f)] = block_at(wx + dx, wy + dy, wz + dz);
                }

                int box_count = registry_.box_count(id);
                for (int bi = 0; bi < box_count; ++bi) {
                    const Aabb& local = registry_.box_at(id, bi);
                    Aabb world_box = local.translated({static_cast<double>(wx),
                                                       static_cast<double>(wy),
                                                       static_cast<double>(wz)});
                    // Liquid top sits lower when the cell above is not liquid.
                    if (def.liquid && neighbour_id[static_cast<size_t>(Face::PosY)] != id)
                        world_box.max.y = std::min(world_box.max.y, static_cast<double>(wy) + 0.875);
                    for (const FaceCorners& fc : kCubeFaces) {
                        Face f = fc.face;
                        uint32_t nid = neighbour_id[static_cast<size_t>(f)];
                        const BlockDef& ndef = registry_.def(nid);
                        // Culling rules.
                        if (ndef.opaque && registry_.is_full_cube(nid)) continue;
                        if (ndef.opaque && bi >= 0 && !def.liquid && registry_.box_count(id) > 0) {
                            // Face of a partial box pressed against an opaque
                            // neighbour that covers that direction is hidden
                            // only for full-cube sources; partial sources keep
                            // their faces (they can be visible over slabs).
                            if (registry_.is_full_cube(id)) continue;
                        }
                        if (def.liquid) {
                            if (ndef.liquid) continue;
                            if (!options.liquid_side_faces && f != Face::PosY && f != Face::NegY &&
                                ndef.solid)
                                continue;
                            if (f == Face::NegY && ndef.liquid) continue;
                        } else if (def.culls_same_type && nid == id) {
                            continue;
                        }
                        int ndx, ndy, ndz;
                        face_offset(f, ndx, ndy, ndz);
                        uint32_t colour = shade_colour(base_colour, face_shade(f));
                        uint32_t tile = def.tiles[static_cast<size_t>(f)];
                        TerrainVertex quad[4];
                        for (int i = 0; i < 4; ++i) {
                            const float (&c)[3] = fc.corner[i];
                            TerrainVertex v;
                            v.x = static_cast<float>(world_box.min.x + (world_box.max.x - world_box.min.x) * c[0]);
                            v.y = static_cast<float>(world_box.min.y + (world_box.max.y - world_box.min.y) * c[1]);
                            v.z = static_cast<float>(world_box.min.z + (world_box.max.z - world_box.min.z) * c[2]);
                            float u_coord = c[fc.u_axis];
                            float v_coord = c[fc.v_axis];
                            if (fc.u_flip) u_coord = 1.0f - u_coord;
                            if (fc.v_flip) v_coord = 1.0f - v_coord;
                            v.u = u_coord;
                            v.v = 1.0f - v_coord;
                            v.colour = colour;
                            v.tile = tile;
                            light_of(wx + ndx, wy + ndy, wz + ndz, v);
                            quad[i] = v;
                        }
                        push_quad(stream, quad, false);
                    }
                }
            }
        }
    }
    return out;
}

} // namespace obsidian
