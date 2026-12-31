#include "engine/settings.h"

#include "engine/math.h"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <type_traits>
#include <unordered_map>
#include <cctype>

namespace obsidian {
namespace {

std::string trim(std::string value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

template <typename T>
void assign_if(std::unordered_map<std::string, std::string>& values, const char* key, T& target) {
    const auto it = values.find(key);
    if (it == values.end()) return;
    if constexpr (std::is_same_v<T, bool>) {
        std::string value = it->second;
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        if (value == "true" || value == "1" || value == "yes" || value == "on") target = true;
        else if (value == "false" || value == "0" || value == "no" || value == "off") target = false;
    } else {
        std::istringstream stream(it->second);
        T parsed{};
        if (stream >> parsed) target = parsed;
    }
}

} // namespace

void Settings::clamp() {
    render_distance = std::clamp(render_distance, 2, 32);
    render_scale_percent = std::clamp(render_scale_percent, 25, 200);
    gui_scale_percent = std::clamp(gui_scale_percent, 50, 200);
    field_of_view = obsidian::clamp(field_of_view, 30.0f, 120.0f);
    mouse_sensitivity = obsidian::clamp(mouse_sensitivity, 0.1f, 3.0f);
    touch_sensitivity = obsidian::clamp(touch_sensitivity, 0.1f, 3.0f);
    master_volume = obsidian::clamp(master_volume, 0.0f, 1.0f);
    music_volume = obsidian::clamp(music_volume, 0.0f, 1.0f);
    sound_volume = obsidian::clamp(sound_volume, 0.0f, 1.0f);
    frame_rate_limit = std::clamp(frame_rate_limit, 0, 240);
    if (player_name.empty() || player_name.size() > 16) player_name = "ObsidianPlayer";
}

bool Settings::load(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) return false;
    std::unordered_map<std::string, std::string> values;
    std::string line;
    while (std::getline(input, line)) {
        line = trim(line);
        if (line.empty() || line.front() == '#') continue;
        const auto equals = line.find('=');
        if (equals == std::string::npos) continue;
        values[trim(line.substr(0, equals))] = trim(line.substr(equals + 1));
    }
    assign_if(values, "render_distance", render_distance);
    assign_if(values, "render_scale", render_scale_percent);
    assign_if(values, "gui_scale", gui_scale_percent);
    assign_if(values, "fov", field_of_view);
    assign_if(values, "mouse_sensitivity", mouse_sensitivity);
    assign_if(values, "touch_sensitivity", touch_sensitivity);
    assign_if(values, "master_volume", master_volume);
    assign_if(values, "music_volume", music_volume);
    assign_if(values, "sound_volume", sound_volume);
    assign_if(values, "frame_rate_limit", frame_rate_limit);
    assign_if(values, "vsync", vsync);
    assign_if(values, "fancy_graphics", fancy_graphics);
    assign_if(values, "smooth_lighting", smooth_lighting);
    assign_if(values, "render_clouds", render_clouds);
    assign_if(values, "show_fps", show_fps);
    assign_if(values, "touch_controls", touch_controls);
    assign_if(values, "auto_jump", auto_jump);
    assign_if(values, "tap_to_sprint", tap_to_sprint);
    assign_if(values, "invert_y", invert_y);
    assign_if(values, "fullscreen", fullscreen);
    assign_if(values, "player_name", player_name);
    assign_if(values, "last_server", last_server);
    const auto api = values.find("graphics_api");
    if (api != values.end()) {
        if (api->second == "vulkan") graphics_api = GraphicsApi::Vulkan;
        else if (api->second == "software") graphics_api = GraphicsApi::Software;
        else graphics_api = GraphicsApi::Automatic;
    }
    clamp();
    return true;
}

bool Settings::save(const std::filesystem::path& path) const {
    std::error_code error;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), error);
    std::ofstream output(path, std::ios::trunc);
    if (!output) return false;
    output << "# Obsidian native client settings\n";
    output << "render_distance=" << render_distance << '\n';
    output << "render_scale=" << render_scale_percent << '\n';
    output << "gui_scale=" << gui_scale_percent << '\n';
    output << "fov=" << field_of_view << '\n';
    output << "mouse_sensitivity=" << mouse_sensitivity << '\n';
    output << "touch_sensitivity=" << touch_sensitivity << '\n';
    output << "master_volume=" << master_volume << '\n';
    output << "music_volume=" << music_volume << '\n';
    output << "sound_volume=" << sound_volume << '\n';
    output << "frame_rate_limit=" << frame_rate_limit << '\n';
    output << "vsync=" << vsync << '\n';
    output << "fancy_graphics=" << fancy_graphics << '\n';
    output << "smooth_lighting=" << smooth_lighting << '\n';
    output << "render_clouds=" << render_clouds << '\n';
    output << "show_fps=" << show_fps << '\n';
    output << "touch_controls=" << touch_controls << '\n';
    output << "auto_jump=" << auto_jump << '\n';
    output << "tap_to_sprint=" << tap_to_sprint << '\n';
    output << "invert_y=" << invert_y << '\n';
    output << "fullscreen=" << fullscreen << '\n';
    output << "graphics_api=" << (graphics_api == GraphicsApi::Vulkan ? "vulkan" :
                                      graphics_api == GraphicsApi::Software ? "software" : "automatic") << '\n';
    output << "player_name=" << player_name << '\n';
    output << "last_server=" << last_server << '\n';
    output.flush();
    return static_cast<bool>(output);
}

} // namespace obsidian
