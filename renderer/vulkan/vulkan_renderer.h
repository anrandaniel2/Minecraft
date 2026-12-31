#pragma once

#include "renderer/renderer.h"
#include "renderer/software_renderer.h"

#if __has_include(<vulkan/vulkan.h>)
#define OBSIDIAN_HAS_VULKAN 1
#include <vulkan/vulkan.h>
#else
#define OBSIDIAN_HAS_VULKAN 0
#endif

namespace obsidian {

class VulkanRenderer final : public Renderer {
public:
    VulkanRenderer() = default;
    ~VulkanRenderer() override;

    static bool available();
    bool initialize(int width, int height, void* native_window = nullptr) override;
    void shutdown() override;
    bool resize(int width, int height) override;
    bool render(const RenderFrame& frame) override;
    std::string backend_name() const override;
    bool supports_vulkan() const override { return available(); }
    const std::uint32_t* pixels() const override;
    int width() const override;
    int height() const override;
    const FrameStats& stats() const override;

private:
    SoftwareRenderer fallback_;
    bool initialized_ = false;
};

} // namespace obsidian
