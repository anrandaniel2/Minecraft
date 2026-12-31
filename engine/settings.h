#pragma once

#include <filesystem>
#include <string>

namespace obsidian {

enum class GraphicsApi { Automatic, Vulkan, Software };

struct Settings {
    int render_distance = 8;
    int render_scale_percent = 100;
    int gui_scale_percent = 100;
    float field_of_view = 70.0f;
    float mouse_sensitivity = 1.0f;
    float touch_sensitivity = 1.0f;
    float master_volume = 0.8f;
    float music_volume = 0.6f;
    float sound_volume = 0.8f;
    int frame_rate_limit = 60;
    bool vsync = true;
    bool fancy_graphics = true;
    bool smooth_lighting = true;
    bool render_clouds = true;
    bool show_fps = false;
    bool touch_controls = true;
    bool auto_jump = false;
    bool tap_to_sprint = false;
    bool invert_y = false;
    bool fullscreen = false;
    GraphicsApi graphics_api = GraphicsApi::Automatic;
    std::string player_name = "ObsidianPlayer";
    std::string last_server;

    bool load(const std::filesystem::path& path);
    bool save(const std::filesystem::path& path) const;
    void clamp();
};

} // namespace obsidian
