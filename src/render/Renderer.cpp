#include "render/Renderer.h"
#include "render/ChunkMesher.h"
#include "world/Lighting.h"
#include "core/Log.h"

#include <algorithm>
#include <cstring>

namespace obsidian::render {
namespace {

inline int64_t key(int32_t x, int32_t z) {
    return (int64_t(uint32_t(x)) << 32) | uint32_t(z);
}

Vec3 cameraForward(float yaw, float pitch) {
    float cp = std::cos(pitch);
    return {std::sin(yaw) * cp, std::sin(pitch), -std::cos(yaw) * cp};
}

} // namespace

bool Renderer::init(uint32_t width, uint32_t height, SurfaceKind kind, void* surfaceData,
                    world::World& world, world::ChunkPipeline& pipeline,
                    ui::Resources& uiResources) {
    width_ = width; height_ = height;
    uiRes_ = &uiResources;
    if (!device_.init(kind, surfaceData, width, height)) {
        Log::warn("Vulkan renderer unavailable; running headless");
        return false;
    }
    // Rebuild procedural/loaded atlas if resource packs changed it later.
    if (!device_.createTextureRgba(atlas_.pixels().data(), kAtlasSize, kAtlasSize, atlasTex_)) return false;
    if (!device_.createTextureRgba(uiRes_->atlasPixels().data(), uiRes_->atlasWidth(), uiRes_->atlasHeight(), uiTex_)) return false;

    pipeline.setOnMesh([this](world::MeshResult&& r) { uploadMesh(std::move(r)); });
    pipeline.setMesher([this, &world](int32_t x, int32_t z, uint32_t /*priority*/, world::MeshResult& res) {
        auto nb = world.neighborhood(x, z);
        if (!nb.center) return;
        auto light = computeLighting(*nb.center, world.registry(), nb.asNeighbors(), world.skyBrightness());
        render::MeshData mesh;
        render::ChunkMesher::build(nb, &light, world.registry(), atlas_, mesh);
        res.opaqueCount = uint32_t(mesh.opaque.size());
        res.cutoutCount = uint32_t(mesh.cutout.size());
        res.translucentCount = uint32_t(mesh.translucent.size());
        res.vertexCount = res.opaqueCount + res.cutoutCount + res.translucentCount;
        res.vertexBytes.resize(size_t(res.vertexCount) * sizeof(Vertex));
        uint8_t* p = res.vertexBytes.data();
        auto copy = [&](const std::vector<Vertex>& v) {
            if (!v.empty()) { std::memcpy(p, v.data(), v.size() * sizeof(Vertex)); p += v.size() * sizeof(Vertex); }
        };
        copy(mesh.opaque); copy(mesh.cutout); copy(mesh.translucent);
        res.revision = nb.center->subChunks.size();
    });
    return true;
}

void Renderer::resize(uint32_t w, uint32_t h) {
    width_ = w; height_ = h;
    device_.resize(w, h);
}

void Renderer::rebuildUiTexture(const ui::UiFrame& frame) {
    (void)frame;
    if (uiRes_ && uiTex_.image == VK_NULL_HANDLE && uiRes_->atlasPixels().empty()) {
        uiRes_->buildAtlas();
    }
}

void Renderer::uploadMesh(world::MeshResult&& result) {
    int64_t k = key(result.x, result.z);
    auto& slot = chunkBuffers_[k];
    device_.destroyBuffer(slot.buffer);
    slot = ChunkGpu{};
    slot.opaque = result.opaqueCount;
    slot.cutout = result.cutoutCount;
    slot.translucent = result.translucentCount;
    slot.revision = result.revision;
    if (result.vertexCount) device_.createBuffer(result.vertexBytes.data(), result.vertexBytes.size(), slot.buffer);
}
void Renderer::removeMesh(int32_t x, int32_t z) {
    auto it = chunkBuffers_.find(key(x, z));
    if (it == chunkBuffers_.end()) return;
    device_.destroyBuffer(it->second.buffer);
    chunkBuffers_.erase(it);
}
void Renderer::clearMeshes() {
    for (auto& [k, v] : chunkBuffers_) device_.destroyBuffer(v.buffer);
    chunkBuffers_.clear();
}

bool Renderer::render(const ui::UiFrame& uiFrame) {
    if (!device_.available()) return false;
    (void)rebuildUiTexture(uiFrame);

    float aspect = float(width_) / float(std::max(1u, height_));
    Mat4 proj = Mat4::perspective(camera_.fov * DEG2RAD, aspect, 0.08f, 1024.0f);
    Vec3 fwd = cameraForward(camera_.yaw, camera_.pitch);
    Mat4 view = Mat4::lookAt(camera_.position, camera_.position + fwd, {0, 1, 0});
    Mat4 vp = Mat4::multiply(proj, view);
    frustum_.extract(vp.m);

    CameraUBO ubo{};
    std::memcpy(ubo.viewProj, vp.m, sizeof(vp.m));
    const float cp[4] = {camera_.position.x, camera_.position.y, camera_.position.z, 1};
    const float fc[4] = {0.56f * skyBrightness_, 0.72f * skyBrightness_, 0.92f * skyBrightness_, 1};
    const float fp[4] = {float(width_ >= height_ ? 48 : 32), 160.0f, skyBrightness_, 0};
    std::memcpy(ubo.cameraPos, cp, sizeof(cp));
    std::memcpy(ubo.fogColor, fc, sizeof(fc));
    std::memcpy(ubo.fogParams, fp, sizeof(fp));

    if (!device_.beginFrame(ubo.fogColor[0], ubo.fogColor[1], ubo.fogColor[2])) return false;
    device_.setDescriptor(&ubo, sizeof(ubo), atlasTex_.view, atlasTex_.sampler);

    // Opaque and cutout chunk passes (frustum culled)
    device_.bindChunkPipeline(false);
    for (auto& [k, chunk] : chunkBuffers_) {
        int32_t cx = int32_t(uint32_t(k >> 32));
        int32_t cz = int32_t(uint32_t(k & 0xffffffffu));
        AABB bounds{{float(cx * 16), float(chunk.minY), float(cz * 16)},
                    {float(cx * 16 + 16), float(chunk.maxY), float(cz * 16 + 16)}};
        if (!frustum_.intersectsAABB(bounds)) continue;
        if (chunk.opaque + chunk.cutout) device_.draw(chunk.buffer, chunk.opaque + chunk.cutout);
    }
    // Translucent pass
    device_.bindChunkPipeline(true);
    for (auto& [k, chunk] : chunkBuffers_) {
        if (!chunk.translucent) continue;
        int32_t cx = int32_t(uint32_t(k >> 32));
        int32_t cz = int32_t(uint32_t(k & 0xffffffffu));
        AABB bounds{{float(cx * 16), float(chunk.minY), float(cz * 16)},
                    {float(cx * 16 + 16), float(chunk.maxY), float(cz * 16 + 16)}};
        if (!frustum_.intersectsAABB(bounds)) continue;
        // Translucent vertices are at the tail of the buffer; draw via offset-aware helper.
        device_.drawOffset(chunk.buffer, chunk.opaque + chunk.cutout, chunk.translucent);
    }

    // UI overlay
    if (!uiFrame.vertices.empty()) {
        if (device_.createBuffer(uiFrame.vertices.data(), uiFrame.vertices.size() * sizeof(ui::UiVertex), uiBuffer_)) {
            device_.bindUiPipeline();
            device_.setDescriptor(&ubo, sizeof(ubo), uiTex_.view, uiTex_.sampler);
            device_.draw(uiBuffer_, uint32_t(uiFrame.vertices.size()));
        }
    }
    return device_.endFrame();
}

} // namespace obsidian::render
