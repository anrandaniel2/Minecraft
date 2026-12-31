#pragma once

#include "meshing/culling.h"
#include "meshing/mesher.h"

#include <map>
#include <memory>
#include <vector>

namespace obsidian {

struct MeshEntry {
    MeshSet meshes;
    std::uint64_t world_revision = 0;
    std::uint64_t edit_revision = 0;
    bool visible = true;
};

class MeshManager {
public:
    void update(const World& world, const Camera& camera, int render_distance,
                bool frustum_culling = true, bool occlusion_culling = true);
    std::vector<MeshInstance> visible_meshes() const;
    void invalidate(const ChunkKey& key);
    void clear();
    std::size_t mesh_count() const { return entries_.size(); }
    std::size_t visible_count() const;

private:
    std::map<ChunkKey, MeshEntry> entries_;
    TerrainMesher mesher_;
    // Coarse screen-tile depth cache supplies conservative occlusion rejection.
    std::map<int, float> tile_depth_;
};

} // namespace obsidian
