#include "engine/application.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>

namespace {

void usage(const char* program) {
    std::cout << "Usage: " << program << " [options] [output.png]\n"
              << "  --game                 create a deterministic local world\n"
              << "  --screenshot PATH      render and save a PNG\n"
              << "  --benchmark [N]        render N frames and report measured timings\n"
              << "  --width N --height N   set the host render size (default 854x480)\n"
              << "  --help                 show this help\n";
}

} // namespace

int main(int argc, char** argv) {
    int width = 854;
    int height = 480;
    int benchmark_frames = 0;
    bool game = false;
    std::string screenshot;
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument == "--help" || argument == "-h") { usage(argv[0]); return 0; }
        if (argument == "--game") game = true;
        else if (argument == "--screenshot" && i + 1 < argc) screenshot = argv[++i];
        else if (argument == "--benchmark") {
            benchmark_frames = 120;
            if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') benchmark_frames = std::atoi(argv[++i]);
        } else if (argument == "--width" && i + 1 < argc) width = std::atoi(argv[++i]);
        else if (argument == "--height" && i + 1 < argc) height = std::atoi(argv[++i]);
        else if (!argument.empty() && argument[0] != '-') screenshot = argument;
        else { std::cerr << "Unknown or incomplete option: " << argument << '\n'; usage(argv[0]); return 2; }
    }
    width = std::max(1, width);
    height = std::max(1, height);
    benchmark_frames = std::max(0, benchmark_frames);

    obsidian::Application application(width, height);
    if (!application.initialize(width, height)) {
        std::cerr << "Could not initialize the native renderer\n";
        return 1;
    }
    if (game) {
        obsidian::WorldOptions options;
        options.name = "Obsidian World";
        options.seed = 867530900;
        application.start_local_world(options);
    }

    if (benchmark_frames > 0) {
        const auto started = std::chrono::steady_clock::now();
        for (int frame = 0; frame < benchmark_frames; ++frame) application.tick(1.0f / 60.0f);
        const auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        const auto& stats = application.renderer()->stats();
        std::cout << "frames=" << benchmark_frames << " elapsed_seconds=" << elapsed
                  << " measured_fps=" << (elapsed > 0.0 ? benchmark_frames / elapsed : 0.0)
                  << " cpu_ms_per_frame=" << stats.cpu_ms << " triangles=" << stats.triangles
                  << " loaded_chunks=" << application.world().chunk_count() << '\n';
        application.shutdown();
        return 0;
    }

    // A headless host has no window event loop. Render a short deterministic sequence;
    // Android and other frontends call Application::tick from their native event loop.
    for (int frame = 0; frame < 2; ++frame) application.tick(1.0f / 60.0f);
    if (!screenshot.empty()) {
        if (!application.save_screenshot(screenshot)) {
            std::cerr << "Could not write " << screenshot << '\n';
            application.shutdown();
            return 1;
        }
        std::cout << "rendered " << application.renderer()->stats().triangles
                  << " triangles to " << screenshot << " using "
                  << application.renderer()->backend_name() << '\n';
    } else {
        std::cout << "Obsidian native controller initialized; screen="
                  << static_cast<int>(application.ui_model().screen) << '\n';
    }
    application.shutdown();
    return 0;
}
