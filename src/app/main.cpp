// Obsidian entry point. Modes:
//   obsidian                  windowed when SDL3+Vulkan are compiled in,
//                             otherwise the headless demo (with a log line)
//   obsidian --demo           generated world, scripted play, meshing stats
//   obsidian --demo --export preview/snapshot.json --bench
//   obsidian --bridge --host 127.0.0.1 --port 19132 --server play.example.com:19132
#include <cstdio>
#include <cstdlib>
#include <string>

#include "application.hpp"
#include "../engine/core/log.hpp"

namespace {
void print_usage() {
    std::printf(
        "Obsidian -- native C++ Minecraft Bedrock client (independent engine)\n"
        "Usage:\n"
        "  obsidian [--demo] [--seed N] [--radius N] [--ticks N] [--bench]\n"
        "           [--export PATH]\n"
        "  obsidian --bridge [--host H] [--port N] [--server ADDRESS:PORT]\n"
        "                     [--seconds N] [--username NAME]\n"
        "  obsidian --window\n");
}

bool arg_value(int argc, char** argv, const std::string& flag, std::string& out) {
    for (int i = 1; i + 1 < argc; ++i) {
        if (flag == argv[i]) {
            out = argv[i + 1];
            return true;
        }
    }
    return false;
}
bool has_arg(int argc, char** argv, const std::string& flag) {
    for (int i = 1; i < argc; ++i)
        if (flag == argv[i]) return true;
    return false;
}
} // namespace

int main(int argc, char** argv) {
    obsidian::Logger::instance().set_min_level(obsidian::LogLevel::Info);
    obsidian::AppConfig config;
    std::string value;
    if (arg_value(argc, argv, "--seed", value)) config.seed = std::strtoull(value.c_str(), nullptr, 10);
    if (arg_value(argc, argv, "--radius", value)) config.demo_radius_chunks = std::atoi(value.c_str());
    if (arg_value(argc, argv, "--ticks", value)) config.demo_ticks = std::atoi(value.c_str());
    if (arg_value(argc, argv, "--export", value)) {
        config.export_snapshot = true;
        config.snapshot_path = value;
    }
    if (has_arg(argc, argv, "--bench")) config.benchmark = true;
    if (arg_value(argc, argv, "--host", value)) config.bridge_host = value;
    if (arg_value(argc, argv, "--port", value)) config.bridge_port = static_cast<uint16_t>(std::atoi(value.c_str()));
    if (arg_value(argc, argv, "--seconds", value)) config.bridge_seconds = std::atof(value.c_str());
    if (arg_value(argc, argv, "--username", value)) config.username = value;
    if (arg_value(argc, argv, "--server", value)) {
        size_t colon = value.rfind(':');
        if (colon != std::string::npos) {
            config.server_address = value.substr(0, colon);
            config.server_port = static_cast<uint16_t>(std::atoi(value.c_str() + colon + 1));
        } else {
            config.server_address = value;
        }
    }
    if (has_arg(argc, argv, "--help") || has_arg(argc, argv, "-h")) {
        print_usage();
        return 0;
    }

    obsidian::Application app;
    if (has_arg(argc, argv, "--bridge")) return app.run_bridge(config);
    if (has_arg(argc, argv, "--demo")) return app.run_headless_demo(config);
    if (has_arg(argc, argv, "--window")) return app.run_windowed(config);
    // Default: windowed when possible, headless demo otherwise.
    return app.run_windowed(config);
}
