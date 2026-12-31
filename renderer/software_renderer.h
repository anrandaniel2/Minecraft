#pragma once

#include "renderer/renderer.h"

#include <vector>

namespace obsidian {

struct CameraVertex {
    Vec3 position;
    std::uint32_t color;
};

class SoftwareRenderer final : public Renderer {
public:
    SoftwareRenderer() = default;
    ~SoftwareRenderer() override;
    bool initialize(int width, int height, void* native_window = nullptr) override;
    void shutdown() override;
    bool resize(int width, int height) override;
    bool render(const RenderFrame& frame) override;
    std::string backend_name() const override { return "native-software"; }
    const std::uint32_t* pixels() const override { return pixels_.data(); }
    int width() const override { return width_; }
    int height() const override { return height_; }
    const FrameStats& stats() const override { return stats_; }
    std::uint32_t pixel(int x, int y) const;

private:
    void clear(const RenderFrame& frame);
    void draw_meshes(const RenderFrame& frame);
    void draw_ui(const RenderFrame& frame);
    void draw_rect(const DrawCommand& command);
    void draw_line(const DrawCommand& command);
    void draw_circle(const DrawCommand& command);
    void draw_text(const DrawCommand& command);
    void blend_pixel(int x, int y, Color color);
    void raster_triangle(const class CameraVertex* vertices, int count, bool transparent);

    int width_ = 0;
    int height_ = 0;
    std::vector<std::uint32_t> pixels_;
    std::vector<float> depth_;
    FrameStats stats_;
    Camera active_camera_;
};

} // namespace obsidian
