#pragma once
#include "world/Chunk.h"
#include "world/World.h"
#include "world/Lighting.h"
#include "render/Atlas.h"
#include <cstdint>
#include <vector>

namespace obsidian::render {

struct Vertex {
    float x, y, z;
    float nx, ny, nz;
    float u, v;
    uint8_t sky, block, ao;
    uint8_t pad;
};
static_assert(sizeof(Vertex) == 36);

struct MeshData {
    int32_t x = 0, z = 0;
    uint32_t revision = 0;
    std::vector<Vertex> opaque;
    std::vector<Vertex> cutout;
    std::vector<Vertex> translucent;
    size_t triangleCount() const { return (opaque.size() + cutout.size() + translucent.size()) / 3; }
    bool empty() const { return opaque.empty() && cutout.empty() && translucent.empty(); }
};

class ChunkMesher {
public:
    static void build(const world::World::Neighborhood& nb,
                      const world::LightData* light,
                      const world::BlockRegistry& registry,
                      const Atlas& atlas,
                      MeshData& out);
};

} // namespace obsidian::render
