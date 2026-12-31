#pragma once

#include "renderer/renderer_types.h"
#include "world/world.h"

#include <memory>

namespace obsidian {

struct MeshSet {
    std::shared_ptr<Mesh> opaque;
    std::shared_ptr<Mesh> transparent;
};

class TerrainMesher {
public:
    MeshSet mesh_chunk(const World& world, const ChunkKey& key) const;
    static bool face_visible(std::uint32_t block, std::uint32_t neighbor, bool transparent_pass);
};

} // namespace obsidian
