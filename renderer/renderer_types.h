#pragma once

#include "engine/math.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace obsidian {

struct Vertex {
    Vec3 position;
    Vec3 normal;
    std::uint32_t color = 0xffffffffu;
    float u = 0.0f;
    float v = 0.0f;
};

struct Aabb {
    Vec3 minimum;
    Vec3 maximum;
};

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    Aabb bounds;
    bool has_bounds = false;
    void recalculate_bounds();
};

struct Camera {
    Vec3 position;
    float yaw = 0.0f;
    float pitch = 0.0f;
    float field_of_view = 70.0f;
    int width = 854;
    int height = 480;
};

struct MeshInstance {
    std::shared_ptr<const Mesh> mesh;
    bool transparent = false;
};

enum class DrawKind { Rectangle, Line, Text, Circle };

struct DrawCommand {
    DrawKind kind = DrawKind::Rectangle;
    Rect bounds;
    Color color;
    Color secondary{0, 0, 0, 0};
    std::string text;
    float thickness = 1.0f;
    float text_scale = 1.0f;
    bool centered = false;
};

struct RenderFrame {
    Camera camera;
    Color sky_top{92, 157, 235};
    Color sky_bottom{190, 220, 245};
    std::vector<MeshInstance> meshes;
    std::vector<DrawCommand> ui;
};

struct FrameStats {
    std::uint64_t frame = 0;
    double cpu_ms = 0.0;
    double gpu_ms = 0.0;
    std::size_t triangles = 0;
    std::size_t draw_calls = 0;
    std::size_t loaded_chunks = 0;
};

} // namespace obsidian
