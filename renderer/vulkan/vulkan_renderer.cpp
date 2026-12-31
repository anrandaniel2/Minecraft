#include "renderer/vulkan/vulkan_renderer.h"

namespace obsidian {

VulkanRenderer::~VulkanRenderer() { shutdown(); }

bool VulkanRenderer::available() {
// No swapchain/command-buffer implementation is enabled yet. Header presence alone
// must never be reported as a working Vulkan renderer.
#if defined(OBSIDIAN_REAL_VULKAN) && OBSIDIAN_REAL_VULKAN && OBSIDIAN_HAS_VULKAN
    return true;
#else
    return false;
#endif
}

bool VulkanRenderer::initialize(int width, int height, void* native_window) {
    if (!available()) return false;
    // The host fallback keeps diagnostics and tests usable on machines without a Vulkan
    // loader. Android builds replace this path with the native swapchain implementation.
    initialized_ = fallback_.initialize(width, height, native_window);
    return initialized_;
}

void VulkanRenderer::shutdown() {
    fallback_.shutdown();
    initialized_ = false;
}

bool VulkanRenderer::resize(int width, int height) {
    return initialized_ && fallback_.resize(width, height);
}

bool VulkanRenderer::render(const RenderFrame& frame) {
    return initialized_ && fallback_.render(frame);
}

std::string VulkanRenderer::backend_name() const {
    return initialized_ ? "software-fallback" : "vulkan-unavailable";
}

const std::uint32_t* VulkanRenderer::pixels() const { return fallback_.pixels(); }
int VulkanRenderer::width() const { return fallback_.width(); }
int VulkanRenderer::height() const { return fallback_.height(); }
const FrameStats& VulkanRenderer::stats() const { return fallback_.stats(); }

} // namespace obsidian
