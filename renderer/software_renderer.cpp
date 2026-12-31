#include "renderer/software_renderer.h"

#include "meshing/culling.h"
#include "renderer/font.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>

namespace obsidian {
namespace {

struct RasterVertex {
    float x = 0.0f;
    float y = 0.0f;
    float inverse_z = 0.0f;
    std::uint32_t color = 0;
};

float edge(const RasterVertex& a, const RasterVertex& b, float x, float y) {
    return (x - a.x) * (b.y - a.y) - (y - a.y) * (b.x - a.x);
}

Color vertex_color(std::uint32_t packed) {
    return {static_cast<std::uint8_t>(packed), static_cast<std::uint8_t>(packed >> 8),
            static_cast<std::uint8_t>(packed >> 16), static_cast<std::uint8_t>(packed >> 24)};
}

std::uint32_t pack_pixel(Color color) {
    return static_cast<std::uint32_t>(color.r) | (static_cast<std::uint32_t>(color.g) << 8) |
           (static_cast<std::uint32_t>(color.b) << 16) | (static_cast<std::uint32_t>(color.a) << 24);
}

Color interpolate_color(Color a, Color b, Color c, float wa, float wb, float wc) {
    const auto channel = [](std::uint8_t av, std::uint8_t bv, std::uint8_t cv,
                            float wa, float wb, float wc) {
        return static_cast<std::uint8_t>(std::clamp(std::lround(av * wa + bv * wb + cv * wc), 0L, 255L));
    };
    return {channel(a.r, b.r, c.r, wa, wb, wc), channel(a.g, b.g, c.g, wa, wb, wc),
            channel(a.b, b.b, c.b, wa, wb, wc), channel(a.a, b.a, c.a, wa, wb, wc)};
}

CameraVertex clip_vertex(const CameraVertex& a, const CameraVertex& b, float near_plane) {
    const auto amount = (near_plane - a.position.z) / (b.position.z - a.position.z);
    return {{lerp(a.position.x, b.position.x, amount), lerp(a.position.y, b.position.y, amount),
             lerp(a.position.z, b.position.z, amount)}, a.color};
}

} // namespace

SoftwareRenderer::~SoftwareRenderer() { shutdown(); }

bool SoftwareRenderer::initialize(int width, int height, void* native_window) {
    (void)native_window;
    return resize(width, height);
}

void SoftwareRenderer::shutdown() {
    pixels_.clear();
    depth_.clear();
    width_ = height_ = 0;
}

bool SoftwareRenderer::resize(int width, int height) {
    width_ = std::max(1, width);
    height_ = std::max(1, height);
    pixels_.assign(static_cast<std::size_t>(width_) * height_, 0xff000000u);
    depth_.assign(pixels_.size(), 0.0f);
    return true;
}

std::uint32_t SoftwareRenderer::pixel(int x, int y) const {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return 0;
    return pixels_[static_cast<std::size_t>(y) * width_ + x];
}

void SoftwareRenderer::clear(const RenderFrame& frame) {
    for (int y = 0; y < height_; ++y) {
        const auto amount = static_cast<float>(y) / std::max(1, height_ - 1);
        const auto color = mix(frame.sky_bottom, frame.sky_top, amount);
        const auto packed = pack_pixel(color);
        for (int x = 0; x < width_; ++x) {
            const auto index = static_cast<std::size_t>(y) * width_ + x;
            pixels_[index] = packed;
            depth_[index] = 0.0f;
        }
    }
}

void SoftwareRenderer::blend_pixel(int x, int y, Color color) {
    if (x < 0 || y < 0 || x >= width_ || y >= height_ || color.a == 0) return;
    const auto index = static_cast<std::size_t>(y) * width_ + x;
    if (color.a == 255) {
        pixels_[index] = pack_pixel(color);
        return;
    }
    const auto destination = vertex_color(pixels_[index]);
    const auto amount = static_cast<float>(color.a) / 255.0f;
    pixels_[index] = pack_pixel(mix(destination, color, amount));
}

void SoftwareRenderer::raster_triangle(const CameraVertex* vertices, int count, bool transparent) {
    if (count != 3) return;
    RasterVertex output[3];
    const auto focal = height_ / (2.0f * std::tan(radians(active_camera_.field_of_view) * 0.5f));
    for (int i = 0; i < 3; ++i) {
        const auto& p = vertices[i].position;
        if (p.z <= 0.0001f) return;
        output[i].x = width_ * 0.5f + p.x / p.z * focal;
        output[i].y = height_ * 0.5f - p.y / p.z * focal;
        output[i].inverse_z = 1.0f / p.z;
        output[i].color = vertices[i].color;
    }
    const auto area = edge(output[0], output[1], output[2].x, output[2].y);
    if (std::abs(area) < 0.0001f) return;
    const auto min_fx = std::min({output[0].x, output[1].x, output[2].x});
    const auto max_fx = std::max({output[0].x, output[1].x, output[2].x});
    const auto min_fy = std::min({output[0].y, output[1].y, output[2].y});
    const auto max_fy = std::max({output[0].y, output[1].y, output[2].y});
    const auto min_x = std::max(0, static_cast<int>(std::floor(min_fx)));
    const auto max_x = std::min(width_ - 1, static_cast<int>(std::ceil(max_fx)));
    const auto min_y = std::max(0, static_cast<int>(std::floor(min_fy)));
    const auto max_y = std::min(height_ - 1, static_cast<int>(std::ceil(max_fy)));
    for (int y = min_y; y <= max_y; ++y) {
        for (int x = min_x; x <= max_x; ++x) {
            const auto px = x + 0.5f;
            const auto py = y + 0.5f;
            const auto w0 = edge(output[1], output[2], px, py) / area;
            const auto w1 = edge(output[2], output[0], px, py) / area;
            const auto w2 = edge(output[0], output[1], px, py) / area;
            if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
            const auto inverse_z = w0 * output[0].inverse_z + w1 * output[1].inverse_z + w2 * output[2].inverse_z;
            const auto index = static_cast<std::size_t>(y) * width_ + x;
            if (inverse_z <= depth_[index]) continue;
            const auto color = interpolate_color(vertex_color(output[0].color), vertex_color(output[1].color),
                                                 vertex_color(output[2].color), w0, w1, w2);
            if (transparent || color.a < 255) blend_pixel(x, y, color);
            else pixels_[index] = pack_pixel(color);
            if (!transparent && color.a == 255) depth_[index] = inverse_z;
        }
    }
    ++stats_.triangles;
}

void SoftwareRenderer::draw_meshes(const RenderFrame& frame) {
    for (const auto& instance : frame.meshes) {
        if (!instance.mesh || instance.mesh->vertices.empty()) continue;
        ++stats_.draw_calls;
        const auto& mesh = *instance.mesh;
        const auto index_count = mesh.indices.empty() ? mesh.vertices.size() : mesh.indices.size();
        for (std::size_t index = 0; index + 2 < index_count; index += 3) {
            const auto ia = mesh.indices.empty() ? index : mesh.indices[index];
            const auto ib = mesh.indices.empty() ? index + 1 : mesh.indices[index + 1];
            const auto ic = mesh.indices.empty() ? index + 2 : mesh.indices[index + 2];
            if (ia >= mesh.vertices.size() || ib >= mesh.vertices.size() || ic >= mesh.vertices.size()) continue;
            CameraVertex input[3]{{
                world_to_camera(frame.camera, mesh.vertices[ia].position), mesh.vertices[ia].color},
                {world_to_camera(frame.camera, mesh.vertices[ib].position), mesh.vertices[ib].color},
                {world_to_camera(frame.camera, mesh.vertices[ic].position), mesh.vertices[ic].color}};
            CameraVertex polygon[4];
            int polygon_count = 0;
            for (int i = 0; i < 3; ++i) {
                const auto& current = input[i];
                const auto& next = input[(i + 1) % 3];
                const bool current_inside = current.position.z >= 0.1f;
                const bool next_inside = next.position.z >= 0.1f;
                if (current_inside) polygon[polygon_count++] = current;
                if (current_inside != next_inside) polygon[polygon_count++] = clip_vertex(current, next, 0.1f);
            }
            for (int i = 1; i + 1 < polygon_count; ++i) {
                const CameraVertex triangle[3]{polygon[0], polygon[i], polygon[i + 1]};
                raster_triangle(triangle, 3, instance.transparent);
            }
        }
    }
}

void SoftwareRenderer::draw_rect(const DrawCommand& command) {
    const auto left = std::max(0, static_cast<int>(std::floor(command.bounds.x)));
    const auto top = std::max(0, static_cast<int>(std::floor(command.bounds.y)));
    const auto right = std::min(width_, static_cast<int>(std::ceil(command.bounds.right())));
    const auto bottom = std::min(height_, static_cast<int>(std::ceil(command.bounds.bottom())));
    for (int y = top; y < bottom; ++y) for (int x = left; x < right; ++x) blend_pixel(x, y, command.color);
    if (command.secondary.a != 0 && command.thickness > 0.0f) {
        const auto t = std::max(1.0f, command.thickness);
        DrawCommand edges = command;
        edges.secondary = Color(0, 0, 0, 0);
        edges.color = command.secondary;
        edges.bounds = {command.bounds.x, command.bounds.y, command.bounds.width, t};
        draw_rect(edges);
        edges.bounds = {command.bounds.x, command.bounds.bottom() - t, command.bounds.width, t};
        draw_rect(edges);
        edges.bounds = {command.bounds.x, command.bounds.y, t, command.bounds.height};
        draw_rect(edges);
        edges.bounds = {command.bounds.right() - t, command.bounds.y, t, command.bounds.height};
        draw_rect(edges);
    }
}

void SoftwareRenderer::draw_line(const DrawCommand& command) {
    auto x0 = static_cast<int>(command.bounds.x);
    auto y0 = static_cast<int>(command.bounds.y);
    const auto x1 = static_cast<int>(command.bounds.x + command.bounds.width);
    const auto y1 = static_cast<int>(command.bounds.y + command.bounds.height);
    const int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    const int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int error = dx + dy;
    const auto radius = std::max(0, static_cast<int>(command.thickness * 0.5f));
    for (;;) {
        for (int oy = -radius; oy <= radius; ++oy) for (int ox = -radius; ox <= radius; ++ox)
            blend_pixel(x0 + ox, y0 + oy, command.color);
        if (x0 == x1 && y0 == y1) break;
        const auto twice = 2 * error;
        if (twice >= dy) { error += dy; x0 += sx; }
        if (twice <= dx) { error += dx; y0 += sy; }
    }
}

void SoftwareRenderer::draw_circle(const DrawCommand& command) {
    const auto cx = command.bounds.x + command.bounds.width * 0.5f;
    const auto cy = command.bounds.y + command.bounds.height * 0.5f;
    const auto rx = std::max(0.5f, command.bounds.width * 0.5f);
    const auto ry = std::max(0.5f, command.bounds.height * 0.5f);
    const auto min_x = std::max(0, static_cast<int>(cx - rx));
    const auto max_x = std::min(width_ - 1, static_cast<int>(cx + rx));
    const auto min_y = std::max(0, static_cast<int>(cy - ry));
    const auto max_y = std::min(height_ - 1, static_cast<int>(cy + ry));
    for (int y = min_y; y <= max_y; ++y) for (int x = min_x; x <= max_x; ++x) {
        const auto dx = (x + 0.5f - cx) / rx;
        const auto dy = (y + 0.5f - cy) / ry;
        const auto distance = dx * dx + dy * dy;
        if (distance <= 1.0f) blend_pixel(x, y, command.color);
        else if (command.secondary.a && distance <= 1.35f) blend_pixel(x, y, command.secondary);
    }
}

void SoftwareRenderer::draw_text(const DrawCommand& command) {
    const auto scale = std::max(0.5f, command.text_scale);
    auto start_x = command.bounds.x;
    if (command.centered) start_x += (command.bounds.width - text_width(command.text, scale)) * 0.5f;
    auto start_y = command.bounds.y;
    if (command.centered) start_y += (command.bounds.height - 7.0f * scale) * 0.5f;
    float cursor = start_x;
    for (const char character : command.text) {
        if (character == ' ') { cursor += 6.0f * scale; continue; }
        const auto rows = glyph_rows(character);
        for (int row = 0; row < 7; ++row) {
            for (int column = 0; column < 5; ++column) {
                if ((rows[row] & (1u << (4 - column))) == 0) continue;
                const auto x0 = static_cast<int>(cursor + column * scale);
                const auto y0 = static_cast<int>(start_y + row * scale);
                const auto x1 = static_cast<int>(std::ceil(cursor + (column + 1) * scale));
                const auto y1 = static_cast<int>(std::ceil(start_y + (row + 1) * scale));
                for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) blend_pixel(x, y, command.color);
            }
        }
        cursor += 6.0f * scale;
    }
}

void SoftwareRenderer::draw_ui(const RenderFrame& frame) {
    for (const auto& command : frame.ui) {
        switch (command.kind) {
        case DrawKind::Rectangle: draw_rect(command); break;
        case DrawKind::Line: draw_line(command); break;
        case DrawKind::Circle: draw_circle(command); break;
        case DrawKind::Text: draw_text(command); break;
        }
    }
}

bool SoftwareRenderer::render(const RenderFrame& frame) {
    const auto started = std::chrono::steady_clock::now();
    if (frame.camera.width > 0 && frame.camera.height > 0 &&
        (frame.camera.width != width_ || frame.camera.height != height_)) resize(frame.camera.width, frame.camera.height);
    active_camera_ = frame.camera;
    active_camera_.width = width_;
    active_camera_.height = height_;
    stats_.triangles = 0;
    stats_.draw_calls = 0;
    clear(frame);
    draw_meshes(frame);
    draw_ui(frame);
    ++stats_.frame;
    stats_.cpu_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    return true;
}

} // namespace obsidian
