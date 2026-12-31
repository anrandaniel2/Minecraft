#pragma once

#include "renderer/renderer_types.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace obsidian {

enum class RendererKind { Automatic, Vulkan, Software };

class Renderer {
public:
    virtual ~Renderer() = default;
    virtual bool initialize(int width, int height, void* native_window = nullptr) = 0;
    virtual void shutdown() = 0;
    virtual bool resize(int width, int height) = 0;
    virtual bool render(const RenderFrame& frame) = 0;
    virtual std::string backend_name() const = 0;
    virtual bool supports_vulkan() const { return false; }
    virtual const std::uint32_t* pixels() const = 0;
    virtual int width() const = 0;
    virtual int height() const = 0;
    virtual const FrameStats& stats() const = 0;
    bool save_png(const std::filesystem::path& path) const;
};

std::unique_ptr<Renderer> create_renderer(RendererKind kind);

} // namespace obsidian
