#include "application.hpp"

#include "../engine/core/json.hpp"
#include "../engine/core/log.hpp"
#include "../engine/core/timing.hpp"
#include "../gameplay/camera.hpp"
#include "../gameplay/inventory.hpp"
#include "../gameplay/items.hpp"
#include "../networking/bridge_client.hpp"
#include "../platform/platform.hpp"
#include "../world/light_solver.hpp"
#include "../worldgen/terrain.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <set>
#include <thread>
#include <tuple>
#include <cmath>
#include <fstream>
#include <sstream>

namespace obsidian {
namespace {

std::atomic<bool> g_stop_requested{false};
void handle_signal(int) { g_stop_requested = true; }

std::vector<uint8_t> read_binary_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    in.seekg(0, std::ios::end);
    std::streampos size = in.tellg();
    in.seekg(0, std::ios::beg);
    std::vector<uint8_t> data(static_cast<size_t>(size));
    in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
    return data;
}

void write_text_file(const std::string& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}

} // namespace

Application::Application()
    : blocks_(make_builtin_registry()),
      store_(blocks_),
      mesher_(blocks_, &tints_),
      null_renderer_(std::make_unique<NullRenderer>()) {
    bus_.subscribe_all([](const Event& e) {
        if (e.type.rfind("session.", 0) == 0)
            LOG_DEBUG("event " + e.type + " a=" + std::to_string(e.a));
    });
}

Application::~Application() = default;

void Application::mesh_all_sections(const WorldSampler& sampler, int32_t dimension,
                                    int32_t min_block_y, int32_t max_block_y) {
    meshes_.clear();
    struct Job { IVec3 origin; };
    std::vector<Job> jobs;
    DimensionRange range = store_.dimension_range(dimension);
    int32_t min_section_y = range.min_block_y();
    int32_t max_section_y = range.max_block_y();
    // Enumerate sections from loaded columns within the requested band.
    std::set<std::tuple<int32_t, int32_t, int32_t>> section_set;
    for (const auto& key : store_.column_keys()) {
        if (key.dimension != dimension) continue;
        for (int32_t sy = min_section_y; sy <= max_section_y; sy += 16) {
            if (sy + 15 < min_block_y || sy > max_block_y) continue;
            section_set.emplace(key.x * 16, sy, key.z * 16);
        }
    }
    for (const auto& [ox, oy, oz] : section_set) jobs.push_back({{ox, oy, oz}});
    meshes_.resize(jobs.size());
    thread_pool_.parallel_for(jobs.size(), [&](size_t i) {
        meshes_[i] = mesher_.mesh_section(sampler, jobs[i].origin);
    });
    for (const auto& mesh : meshes_) null_renderer_->present(mesh);
}

void Application::export_snapshot(const AppConfig& config, const WorldSampler& sampler) {
    (void)sampler;
    JsonValue root = JsonValue::object();
    root.set("seed", JsonValue(static_cast<int64_t>(config.seed)));
    root.set("player", JsonValue::array());
    JsonValue player = JsonValue::object();
    player.set("x", JsonValue(player_.position.x));
    player.set("y", JsonValue(player_.position.y));
    player.set("z", JsonValue(player_.position.z));
    player.set("yaw", JsonValue(player_.yaw_degrees));
    player.set("pitch", JsonValue(player_.pitch_degrees));
    root.set("player", player);

    JsonValue triangles = JsonValue::array();
    size_t exported = 0;
    const size_t kMaxTriangles = 60000;
    for (const auto& mesh : meshes_) {
        const MeshStream* streams[3] = {&mesh.opaque, &mesh.translucent, &mesh.liquid};
        for (const MeshStream* stream : streams) {
            for (size_t i = 0; i + 2 < stream->indices.size() && exported < kMaxTriangles; i += 3) {
                JsonValue tri = JsonValue::array();
                for (int k = 0; k < 3; ++k) {
                    const TerrainVertex& v = stream->vertices[stream->indices[i + k]];
                    JsonValue corner = JsonValue::array();
                    corner.push(JsonValue(static_cast<double>(v.x)));
                    corner.push(JsonValue(static_cast<double>(v.y)));
                    corner.push(JsonValue(static_cast<double>(v.z)));
                    tri.push(corner);
                }
                const TerrainVertex& v0 = stream->vertices[stream->indices[i]];
                uint8_t r, g, b, a;
                unpack_abgr(v0.colour, r, g, b, a);
                char hex[16];
                std::snprintf(hex, sizeof(hex), "#%02x%02x%02x", r, g, b);
                tri.push(JsonValue(std::string(hex)));
                // Light level for preview shading (0..255 combined).
                float light = (std::max(v0.sky_light, v0.block_light) / 15.0f) * 255.0f;
                tri.push(JsonValue(static_cast<double>(light)));
                triangles.push(std::move(tri));
                ++exported;
            }
        }
    }
    root.set("triangles", std::move(triangles));
    root.set("exported_triangles", JsonValue(static_cast<int64_t>(exported)));
    write_text_file(config.snapshot_path, root.dump(1));
    LOG_INFO("snapshot: wrote " + std::to_string(exported) + " triangles to " +
             config.snapshot_path);
}

int Application::run_headless_demo(const AppConfig& config) {
    LOG_INFO("Obsidian headless demo (seed=" + std::to_string(config.seed) + ")");
    TerrainGenerator generator(config.seed);
    generator.generate_area(store_, kOverworldDimension, 0, 0, config.demo_radius_chunks);

    int32_t radius_blocks = (config.demo_radius_chunks + 1) * 16;
    LightSolveStats light = solve_light_region(
        store_, kOverworldDimension, {-radius_blocks, store_.dimension_range(kOverworldDimension).min_block_y(), -radius_blocks},
        {radius_blocks - 1, 128, radius_blocks - 1});
    LOG_INFO("light solver: visited=" + std::to_string(light.cells_visited) +
             " changed=" + std::to_string(light.cells_changed));

    ChunkStoreSampler sampler(store_, kOverworldDimension, 1);
    ChunkCollisionWorld collision(sampler, blocks_);

    int32_t spawn_surface = generator.surface_height(8, 8);
    player_ = PlayerState{};
    player_.position = {8.5, static_cast<double>(spawn_surface + 1), 8.5};
    player_.yaw_degrees = 0.0;

    // Scripted walk: calm walk, a jump, then a sprint burst.
    uint64_t start_tick = player_.tick;
    for (int32_t t = 0; t < config.demo_ticks; ++t) {
        MovementInput input;
        input.yaw_degrees = player_.yaw_degrees;
        input.forward = 1.0;
        input.jump_pressed = (t == 30);
        input.jumping = (t >= 30 && t <= 38);
        if (t >= 60 && t < 95) input.sprinting = true;
        else if (t >= 30 && t < 60) input.yaw_degrees = player_.yaw_degrees = 20.0;
        simulator_.tick(player_, input, collision);
        prediction_.record(player_, input);
    }
    LOG_INFO("player after " + std::to_string(config.demo_ticks) + " ticks @ (" +
             std::to_string(player_.position.x) + ", " +
             std::to_string(player_.position.y) + ", " +
             std::to_string(player_.position.z) + ") ground=" +
             (player_.on_ground ? "yes" : "no") +
             " ticks_simulated=" + std::to_string(player_.tick - start_tick));

    double mesh_start = steady_now_seconds();
    mesh_all_sections(sampler, kOverworldDimension,
                      store_.dimension_range(kOverworldDimension).min_block_y(),
                      store_.dimension_range(kOverworldDimension).max_block_y());
    double mesh_seconds = steady_now_seconds() - mesh_start;
    uint64_t total_quads = 0;
    for (const auto& m : meshes_) total_quads += m.total_quads();
    LOG_INFO("meshed " + std::to_string(meshes_.size()) + " sections, " +
             std::to_string(total_quads) + " quads in " +
             std::to_string(mesh_seconds * 1000.0) + " ms (threads=" +
             std::to_string(thread_pool_.worker_count()) + ")");

    if (config.benchmark && !meshes_.empty()) {
        double bench_start = steady_now_seconds();
        size_t done = 0;
        thread_pool_.parallel_for(static_cast<size_t>(config.benchmark_sections),
                                  [&](size_t i) {
                                      IVec3 origin{(static_cast<int32_t>(i % 8) - 4) * 16,
                                                   generator.surface_height(0, 0) / 16 * 16,
                                                   (static_cast<int32_t>(i / 8) - 2) * 16};
                                      auto out = mesher_.mesh_section(sampler, origin);
                                      (void)out;
                                      ++done;
                                  });
        double bench_ms = (steady_now_seconds() - bench_start) * 1000.0;
        LOG_INFO("benchmark: " + std::to_string(done) + " section meshes in " +
                 std::to_string(bench_ms) + " ms (" +
                 std::to_string(bench_ms / std::max(1, config.benchmark_sections)) +
                 " ms/section aggregate)");
    }

    if (config.export_snapshot) export_snapshot(config, sampler);

    LOG_INFO("demo complete: columns=" + std::to_string(store_.column_count()) +
             " sections_stored=" + std::to_string(store_.section_count()) +
             " presented_quads=" + std::to_string(null_renderer_->quads_presented));
    return 0;
}

int Application::run_windowed(const AppConfig& config) {
    auto platform = create_platform();
    WindowConfig window_config;
    window_config.title = "Obsidian";
    if (!platform->init(window_config)) {
        LOG_ERROR("application: platform init failed");
        return 2;
    }
    if (platform->is_headless()) {
        LOG_WARN("application: no window backend compiled in (SDL3); "
                 "falling back to the headless demo. Build with OBSIDIAN_SDL=ON "
                 "and a Vulkan SDK for the interactive client.");
        platform->shutdown();
        return run_headless_demo(config);
    }

    // Generated local world (creative singleplayer path).
    TerrainGenerator generator(config.seed);
    generator.generate_area(store_, kOverworldDimension, 0, 0, config.demo_radius_chunks);
    int32_t radius_blocks = (config.demo_radius_chunks + 1) * 16;
    solve_light_region(store_, kOverworldDimension,
                       {-radius_blocks, store_.dimension_range(kOverworldDimension).min_block_y(), -radius_blocks},
                       {radius_blocks - 1, 128, radius_blocks - 1});
    ChunkStoreSampler sampler(store_, kOverworldDimension, 1);
    ChunkCollisionWorld collision(sampler, blocks_);
    mesh_all_sections(sampler, kOverworldDimension,
                      store_.dimension_range(kOverworldDimension).min_block_y(),
                      store_.dimension_range(kOverworldDimension).max_block_y());

    player_ = PlayerState{};
    int32_t surface = generator.surface_height(8, 8);
    player_.position = {8.5, static_cast<double>(surface + 1), 8.5};

    auto vulkan = make_vulkan_if_available(platform->native_window_handle());
    if (vulkan && vulkan->available()) {
        std::vector<uint8_t> vert = read_binary_file(config.shader_dir + "/terrain.spv");
        std::vector<uint8_t> frag = read_binary_file(config.shader_dir + "/terrain.frag.spv");
        if (vert.empty() || frag.empty()) {
            LOG_WARN("windowed: terrain SPIR-V not found in " + config.shader_dir +
                     " (compile with glslangValidator); rendering clear frames only");
        }
    }

    Camera camera;
    FixedTimestep fixed;
    double last_time = steady_now_seconds();
    bool running = true;
    bool mouse_captured = false;
    while (running) {
        double now = steady_now_seconds();
        double delta = std::min(0.1, now - last_time);
        last_time = now;
        auto events = platform->poll_events();
        InputState& input_state = platform->input();
        for (const auto& e : events) {
            if (e.kind == PlatformEvent::Kind::Close) running = false;
            if (e.kind == PlatformEvent::Kind::KeyDown && e.key == Key::Esc) {
                if (mouse_captured) mouse_captured = false;
                else running = false;
            }
            if (e.kind == PlatformEvent::Kind::MouseButtonDown && !mouse_captured)
                mouse_captured = true;
        }
        player_.yaw_degrees += input_state.mouse_dx * 0.15;
        player_.pitch_degrees = std::max(-89.0, std::min(89.0, player_.pitch_degrees +
                                                                  input_state.mouse_dy * 0.15));
        input_state.clear_deltas();

        int steps = fixed.advance(delta);
        if (steps > 0) {
            double forward = 0.0, strafe = 0.0;
            movement_axes(input_state, forward, strafe);
            MovementInput input;
            input.forward = forward;
            input.strafe = strafe;
            input.yaw_degrees = player_.yaw_degrees;
            input.pitch_degrees = player_.pitch_degrees;
            input.jumping = input_state.key_down(Key::Space);
            input.jump_pressed = input_state.key_down(Key::Space);
            input.sprinting = input_state.key_down(Key::Control);
            input.sneaking = input_state.key_down(Key::Shift);
            for (int i = 0; i < steps; ++i) {
                simulator_.tick(player_, input, collision);
                prediction_.record(player_, input);
            }
        }

        if (vulkan && vulkan->available()) {
            FrameUniforms uniforms;
            auto view = camera.view_matrix(player_, &collision);
            auto proj = camera.projection_matrix(static_cast<float>(platform->width()) /
                                                 std::max(1, platform->height()));
            uniforms.view_projection = proj * view;
            std::vector<const GpuMesh*> draw_list;
            // Upload-once GPU cache keyed by section index in meshes_.
            // (Dirty-section remeshing hooks in here as sections change.)
            for (size_t i = 0; i < meshes_.size(); ++i) {
                auto key = SubChunkKey{kOverworldDimension, static_cast<int32_t>(i), 0, 0};
                (void)key;
                if (gpu_meshes_.find({0, static_cast<int32_t>(i), 0, 0}) == gpu_meshes_.end()) {
                    std::vector<GpuMesh> uploaded;
                    const MeshOutput& mesh = meshes_[i];
                    auto upload_stream = [&](const MeshStream& stream, bool translucent) {
                        if (stream.empty()) return;
                        GpuMesh gm;
                        if (vulkan->upload_mesh(stream.vertices.data(), stream.vertices.size(),
                                                stream.indices.data(), stream.indices.size(),
                                                translucent, gm))
                            uploaded.push_back(gm);
                    };
                    upload_stream(mesh.opaque, false);
                    upload_stream(mesh.translucent, true);
                    upload_stream(mesh.liquid, true);
                    gpu_meshes_.emplace(SubChunkKey{0, static_cast<int32_t>(i), 0, 0},
                                        std::move(uploaded));
                }
                for (auto& gm : gpu_meshes_[{0, static_cast<int32_t>(i), 0, 0}])
                    draw_list.push_back(&gm);
            }
            auto result = vulkan->draw_frame(uniforms, draw_list);
            if (result == VulkanContext::FrameResult::NeedsResize)
                vulkan->create_swapchain(static_cast<uint32_t>(platform->width()),
                                         static_cast<uint32_t>(platform->height()));
        }
    }
    if (vulkan) {
        for (auto& [key, list] : gpu_meshes_) {
            (void)key;
            for (auto& gm : list) vulkan->destroy_mesh(gm);
        }
        vulkan->destroy_swapchain();
        vulkan->shutdown();
    }
    platform->shutdown();
    return 0;
}

int Application::run_bridge(const AppConfig& config) {
    g_stop_requested = false;
    std::signal(SIGINT, handle_signal);
    std::signal(SIGTERM, handle_signal);

    BridgeClient bridge;
    if (!bridge.connect(config.bridge_host, config.bridge_port)) {
        LOG_ERROR("bridge: Go core unreachable at " + config.bridge_host + ":" +
                  std::to_string(config.bridge_port) +
                  ". Start the bedrock-core service first (docs/NETWORKING.md).");
        return 2;
    }
    BedrockSession session(bridge, store_, blocks_, &bus_);

    // Local item registry for inventory events (canonical wearable ids).
    auto item_defs = make_builtin_items(blocks_.all_blocks());
    (void)item_defs;
    Inventory inventory(item_defs);

    session.set_callbacks({
        [this](const PlayerCorrection& correction) {
            LOG_INFO("correction tick=" + std::to_string(correction.tick) + " pos=(" +
                     std::to_string(correction.position.x) + ", " +
                     std::to_string(correction.position.y) + ", " +
                     std::to_string(correction.position.z) + ")");
            // Server correction becomes the new prediction anchor; later
            // inputs replay on next tick inside a full client loop. Here
            // we adopt its position directly (foundation path).
            player_.position = correction.position;
            player_.yaw_degrees = correction.yaw_degrees;
            player_.pitch_degrees = correction.pitch_degrees;
            player_.on_ground = correction.on_ground;
            player_.tick = correction.tick;
        },
        [&inventory](const std::vector<ItemStack>& stacks) {
            for (size_t i = 0; i < stacks.size() && i < Inventory::kMainSlots; ++i)
                inventory.slot(i) = stacks[i];
            LOG_INFO("inventory: " + std::to_string(stacks.size()) + " stacks synced");
        },
        [](const std::string& message) { LOG_INFO("chat: " + message); },
    });

    if (!config.server_address.empty()) {
        if (!session.connect_to(config.server_address, config.server_port, config.username))
            return 2;
    }

    double start = steady_now_seconds();
    while (!g_stop_requested.load()) {
        session.poll();
        if (session.playing()) {
            ChunkStoreSampler sampler(store_, session.dimension(), 1);
            ChunkCollisionWorld collision(sampler, blocks_);
            MovementInput input;
            input.yaw_degrees = player_.yaw_degrees;
            simulator_.tick(player_, input, collision);
            prediction_.record(player_, input);
            session.send_move(player_.position, player_.yaw_degrees, player_.pitch_degrees,
                              player_.on_ground, player_.tick);
        }
        if (steady_now_seconds() - start > config.bridge_seconds) break;
        // Small sleep to avoid a hot spin while the core is idle.
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    session.disconnect();
    bridge.close();
    LOG_INFO("bridge session ended: state=" +
             std::to_string(static_cast<int>(session.state())) +
             " columns=" + std::to_string(store_.column_count()));
    return session.playing() ? 0 : 0;
}

std::unique_ptr<VulkanContext> Application::make_vulkan_if_available(void* surface) {
    auto context = std::make_unique<VulkanContext>();
    if (!context->init(surface)) {
        LOG_WARN("windowed: Vulkan unavailable: " + context->unavailable_reason());
        return nullptr;
    }
    return context;
}

} // namespace obsidian
