#include "meshing/mesher.h"

#include <array>
#include <cmath>

namespace obsidian {
namespace {

std::uint32_t pack_color(const BlockDefinition& definition, float shade) {
    const auto channel = [shade](std::uint8_t value) {
        return static_cast<std::uint32_t>(std::clamp(static_cast<int>(value * shade), 0, 255));
    };
    return 0xff000000u | (channel(definition.blue) << 16) |
           (channel(definition.green) << 8) | channel(definition.red);
}

struct Face {
    Vec3 normal;
    std::array<Vec3, 4> corners;
    float shade;
};

const std::array<Face, 6>& faces() {
    static const std::array<Face, 6> value = {{
        Face{Vec3(1, 0, 0), {{Vec3(1, 0, 0), Vec3(1, 0, 1), Vec3(1, 1, 1), Vec3(1, 1, 0)}}, 0.78f},
        Face{Vec3(-1, 0, 0), {{Vec3(0, 0, 1), Vec3(0, 0, 0), Vec3(0, 1, 0), Vec3(0, 1, 1)}}, 0.78f},
        Face{Vec3(0, 1, 0), {{Vec3(0, 1, 1), Vec3(1, 1, 1), Vec3(1, 1, 0), Vec3(0, 1, 0)}}, 1.0f},
        Face{Vec3(0, -1, 0), {{Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(1, 0, 1), Vec3(0, 0, 1)}}, 0.52f},
        Face{Vec3(0, 0, 1), {{Vec3(1, 0, 1), Vec3(0, 0, 1), Vec3(0, 1, 1), Vec3(1, 1, 1)}}, 0.64f},
        Face{Vec3(0, 0, -1), {{Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(1, 1, 0), Vec3(0, 1, 0)}}, 0.64f}
    }};
    return value;
}

void add_quad(Mesh& mesh, const BlockPos& block, const Face& face, std::uint32_t color) {
    const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
    for (const auto& corner : face.corners) {
        mesh.vertices.push_back({Vec3(block.x + corner.x, block.y + corner.y, block.z + corner.z),
                                 face.normal, color, 0.0f, 0.0f});
    }
    mesh.indices.insert(mesh.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

} // namespace

bool TerrainMesher::face_visible(std::uint32_t block, std::uint32_t neighbor, bool transparent_pass) {
    if (block == 0 || neighbor == block) return false;
    const auto* definition = BlockRegistry::instance().get(block);
    const bool liquid = definition && definition->liquid;
    if (transparent_pass != liquid) return false;
    if (liquid) return neighbor == 0 || !is_liquid(neighbor);
    return is_transparent(neighbor);
}

MeshSet TerrainMesher::mesh_chunk(const World& world, const ChunkKey& key) const {
    auto opaque = std::make_shared<Mesh>();
    auto transparent = std::make_shared<Mesh>();
    const auto chunk = world.get_chunk(key);
    if (!chunk) return {opaque, transparent};
    // Iterate the column's possible blocks. Packed storage is queried directly;
    // no second flat block array is retained by the mesher.
    for (int local_y = -64; local_y < 80; ++local_y) {
        for (int x = 0; x < 16; ++x) {
            for (int z = 0; z < 16; ++z) {
                const auto world_x = key.x * 16 + x;
                const auto world_z = key.z * 16 + z;
                const auto block = chunk->get_block(world_x, local_y, world_z);
                if (block == 0) continue;
                const auto* definition = BlockRegistry::instance().get(block);
                if (!definition) continue;
                const bool transparent_pass = definition->liquid;
                auto& mesh = transparent_pass ? *transparent : *opaque;
                static constexpr std::array<Vec3, 6> offsets{
                    Vec3(1, 0, 0), Vec3(-1, 0, 0), Vec3(0, 1, 0),
                    Vec3(0, -1, 0), Vec3(0, 0, 1), Vec3(0, 0, -1)};
                for (std::size_t face_index = 0; face_index < offsets.size(); ++face_index) {
                    const auto offset = offsets[face_index];
                    const auto neighbor = world.get_block(world_x + static_cast<int>(offset.x),
                                                          local_y + static_cast<int>(offset.y),
                                                          world_z + static_cast<int>(offset.z));
                    if (!face_visible(block, neighbor, transparent_pass)) continue;
                    add_quad(mesh, {world_x, local_y, world_z}, faces()[face_index],
                             pack_color(*definition, faces()[face_index].shade));
                }
            }
        }
    }
    opaque->recalculate_bounds();
    transparent->recalculate_bounds();
    return {std::move(opaque), std::move(transparent)};
}

} // namespace obsidian
