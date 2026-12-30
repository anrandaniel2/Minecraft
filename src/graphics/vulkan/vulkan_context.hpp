#pragma once
// Vulkan renderer context (custom engine infrastructure, no framework).
//
// Compiled in two modes by the build:
//   * OBSIDIAN_HAS_VULKAN defined (CMake found the Vulkan SDK/loader):
//     full implementation in vulkan_context.cpp -- instance, physical
//     device selection, logical device, swapchain, depth, descriptor
//     sets, atlas texture, terrain pipelines (opaque + blended), command
//     buffers and per-frame submission.
//   * otherwise: a stub that reports unavailable. The application then
//     runs headless (simulation + meshing still fully functional) and
//     says so in the log instead of pretending to render.
//
// Surface creation is platform-owned (SDL_Vulkan_CreateSurface on
// desktop, VK_KHR_android_surface on Android) and passed in as an opaque
// VkSurfaceKHR handle.
#include <cstdint>
#include <string>
#include <vector>

#include "../vertex.hpp"
#include "../../engine/core/math.hpp"

namespace obsidian {

struct GpuBuffer {
    void* buffer = nullptr; // VkBuffer
    void* memory = nullptr; // VkDeviceMemory
    size_t size = 0;
};

struct GpuMesh {
    GpuBuffer vertices;
    GpuBuffer indices;
    uint32_t index_count = 0;
    bool translucent = false;
    bool valid() const { return buffer_ok(vertices) && buffer_ok(indices); }
    static bool buffer_ok(const GpuBuffer& b) { return b.buffer != nullptr; }
};

struct FrameUniforms {
    Mat4 view_projection{};
    float fog_colour[4] = {0.62f, 0.72f, 0.88f, 1.0f};
    float fog_near_far[2] = {32.0f, 96.0f};
    float time_of_day = 0.6f;
    float _pad[3] = {0, 0, 0};
};

class VulkanContext {
public:
    VulkanContext() = default;
    VulkanContext(const VulkanContext&) = delete;
    VulkanContext& operator=(const VulkanContext&) = delete;
    ~VulkanContext();

    bool available() const { return implemented_; }
    const std::string& unavailable_reason() const { return unavailable_reason_; }

    // `surface` is a VkSurfaceKHR borrowed by the caller (may be null for
    // offscreen-capable headless probing; swapchain ops then no-op).
    bool init(void* surface, bool enable_validation = false);
    void shutdown();

    bool create_swapchain(uint32_t width, uint32_t height);
    void destroy_swapchain();

    // Compiles pipeline state from SPIR-V binaries (read by the app).
    bool load_shaders(const std::vector<uint8_t>& vertex_spirv,
                      const std::vector<uint8_t>& fragment_spirv);
    // Uploads an RGBA8 atlas texture (w*h*4 bytes, row-major top-down).
    bool upload_atlas_texture(const uint8_t* rgba, uint32_t width, uint32_t height);

    GpuBuffer create_buffer(size_t bytes, bool vertex_buffer_usage) const;
    void destroy_buffer(GpuBuffer& buffer) const;
    bool upload_mesh(const TerrainVertex* vertices, size_t vertex_count,
                     const uint32_t* indices, size_t index_count, bool translucent,
                     GpuMesh& out) const;
    void destroy_mesh(GpuMesh& mesh) const;

    enum class FrameResult : uint8_t { Drawn, Skipped, NeedsResize };
    FrameResult draw_frame(const FrameUniforms& uniforms, const std::vector<const GpuMesh*>& meshes);
    bool pipeline_ready() const { return pipeline_ready_; }
    uint32_t swapchain_image_count() const { return swapchain_views_; }

private:
    bool implemented_ = false;
    bool pipeline_ready_ = false;
    std::string unavailable_reason_;
    uint32_t swapchain_views_ = 0;
    // Real state lives in the .cpp behind the Vulkan build flag; the
    // stub keeps these zeroed. Stored as opaque storage to keep this
    // header includable without Vulkan headers.
    struct Impl;
    Impl* impl_ = nullptr;
};

} // namespace obsidian
