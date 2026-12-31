#pragma once
#include "render/VulkanDevice.h"
#include "render/Atlas.h"
#include "ui/Resources.h"
#include "ui/Ui.h"
#include "world/ChunkPipeline.h"
#include "core/Math.h"
#include <map>
#include <memory>

namespace obsidian::render {

struct Camera {
    Vec3 position{0, 72, 0};
    float yaw = 0, pitch = 0;
    float fov = 70.0f;
};

class Renderer {
public:
    bool init(uint32_t width, uint32_t height, SurfaceKind kind, void* surfaceData,
              world::World& world, world::ChunkPipeline& pipeline,
              ui::Resources& uiResources);
    bool available() const { return device_.available(); }
    const char* adapterName() const { return device_.adapterName(); }
    void resize(uint32_t w, uint32_t h);
    void setCamera(const Camera& c) { camera_ = c; }
    Camera& camera() { return camera_; }
    void uploadMesh(world::MeshResult&& result);
    void removeMesh(int32_t x, int32_t z);
    void clearMeshes();
    size_t chunkMeshCount() const { return chunkBuffers_.size(); }
    void setSkyBrightness(float v) { skyBrightness_ = v; }
    bool render(const ui::UiFrame& uiFrame);
    void waitIdle() { device_.waitIdle(); }
    Atlas& atlas() { return atlas_; }
    VulkanDevice& vulkan() { return device_; }

private:
    struct ChunkGpu {
        GpuBuffer buffer;
        uint32_t opaque = 0, cutout = 0, translucent = 0;
        int32_t minY = -64, maxY = 320;
        uint32_t revision = 0;
    };
    struct CameraUBO {
        float viewProj[16];
        float cameraPos[4];
        float fogColor[4];
        float fogParams[4];
    };

    void rebuildUiTexture(const ui::UiFrame& frame);
    Frustum frustum_;

    VulkanDevice device_;
    Atlas atlas_;
    GpuTexture atlasTex_;
    GpuTexture uiTex_;
    GpuBuffer uiBuffer_;
    std::map<int64_t, ChunkGpu> chunkBuffers_;
    ui::Resources* uiRes_ = nullptr;
    Camera camera_;
    float skyBrightness_ = 1.0f;
    uint32_t width_ = 1, height_ = 1;
};

} // namespace obsidian::render
