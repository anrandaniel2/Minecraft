#include "meshing/mesh_manager.h"

#include <algorithm>
#include <cmath>

namespace obsidian {

void MeshManager::invalidate(const ChunkKey& key) { entries_.erase(key); tile_depth_.clear(); }
void MeshManager::clear() { entries_.clear(); tile_depth_.clear(); }

void MeshManager::update(const World& world, const Camera& camera, int render_distance,
                         bool frustum_culling, bool occlusion_culling) {
    const auto keys = world.chunk_keys();
    const auto center_x = floor_div(static_cast<int>(std::floor(camera.position.x)), 16);
    const auto center_z = floor_div(static_cast<int>(std::floor(camera.position.z)), 16);
    tile_depth_.clear();
    for (const auto& key : keys) {
        if (key.dimension != world.options().dimension ||
            std::abs(key.x - center_x) > render_distance || std::abs(key.z - center_z) > render_distance) {
            entries_.erase(key);
            continue;
        }
        const auto chunk = world.get_chunk(key);
        const auto revision = chunk ? chunk->revision() : 0;
        const auto edit_revision = world.edit_revision();
        auto it = entries_.find(key);
        if (it == entries_.end() || it->second.world_revision != revision ||
            it->second.edit_revision != edit_revision) {
            MeshEntry entry;
            entry.meshes = mesher_.mesh_chunk(world, key);
            entry.world_revision = revision;
            entry.edit_revision = edit_revision;
            it = entries_.insert_or_assign(key, std::move(entry)).first;
        }
        bool visible = true;
        if (frustum_culling) {
            visible = false;
            const auto far = static_cast<float>(render_distance + 2) * 16.0f;
            if (it->second.meshes.opaque && it->second.meshes.opaque->has_bounds &&
                aabb_in_frustum(camera, it->second.meshes.opaque->bounds, 0.1f, far)) visible = true;
            if (!visible && it->second.meshes.transparent && it->second.meshes.transparent->has_bounds &&
                aabb_in_frustum(camera, it->second.meshes.transparent->bounds, 0.1f, far)) visible = true;
        }
        it->second.visible = visible;
        if (!visible || !occlusion_culling || !it->second.meshes.opaque ||
            it->second.meshes.opaque->vertices.empty()) continue;
        // Project the chunk center into a coarse tile. A nearer opaque chunk in the same
        // tile is allowed to reject this chunk on the next conservative pass.
        const auto center = Vec3(key.x * 16 + 8.0f, camera.position.y, key.z * 16 + 8.0f);
        const auto p = world_to_camera(camera, center);
        if (p.z <= 0.1f) continue;
        const auto focal = camera.height / (2.0f * std::tan(radians(camera.field_of_view) * 0.5f));
        const auto sx = camera.width * 0.5f + p.x / p.z * focal;
        const auto sy = camera.height * 0.5f - p.y / p.z * focal;
        const auto tile_x = static_cast<int>(sx / 32.0f);
        const auto tile_y = static_cast<int>(sy / 32.0f);
        const auto tile = tile_x * 10000 + tile_y;
        const auto distance = std::abs(key.x - center_x) + std::abs(key.z - center_z);
        const auto existing = tile_depth_.find(tile);
        if (existing != tile_depth_.end() && existing->second < distance) {
            it->second.visible = false;
        } else {
            tile_depth_[tile] = static_cast<float>(distance);
        }
    }
}

std::vector<MeshInstance> MeshManager::visible_meshes() const {
    std::vector<MeshInstance> result;
    for (const auto& [key, entry] : entries_) {
        if (!entry.visible) continue;
        if (entry.meshes.opaque && !entry.meshes.opaque->vertices.empty())
            result.push_back({entry.meshes.opaque, false});
        if (entry.meshes.transparent && !entry.meshes.transparent->vertices.empty())
            result.push_back({entry.meshes.transparent, true});
    }
    return result;
}

std::size_t MeshManager::visible_count() const {
    std::size_t count = 0;
    for (const auto& [key, entry] : entries_) if (entry.visible) ++count;
    return count;
}

} // namespace obsidian
