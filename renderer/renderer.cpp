#include "renderer/renderer.h"

#include "renderer/image.h"
#include "renderer/software_renderer.h"
#include "renderer/vulkan/vulkan_renderer.h"

namespace obsidian {

bool Renderer::save_png(const std::filesystem::path& path) const {
    return write_png(path, width(), height(), pixels());
}

std::unique_ptr<Renderer> create_renderer(RendererKind kind) {
    if (kind == RendererKind::Vulkan) return std::make_unique<VulkanRenderer>();
    if (kind == RendererKind::Software) return std::make_unique<SoftwareRenderer>();
#ifdef OBSIDIAN_HAS_VULKAN
    if (VulkanRenderer::available()) return std::make_unique<VulkanRenderer>();
#endif
    return std::make_unique<SoftwareRenderer>();
}

} // namespace obsidian
