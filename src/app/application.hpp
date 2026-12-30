#pragma once
// Application orchestration: owns registries, world store, player,
// prediction history and the frame loop. Modes:
//   * headless demo  -- generated world, scripted physics, parallel
//                       meshing, optional snapshot export + benchmarks
//   * windowed       -- SDL3 window + Vulkan terrain rendering when both
//                       are compiled in; otherwise an honest log line and
//                       fallback to the headless demo
//   * bridge         -- native client session against the Go core
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "../engine/core/event.hpp"
#include "../engine/core/thread_pool.hpp"
#include "../gameplay/prediction.hpp"
#include "../gameplay/player_physics.hpp"
#include "../graphics/vulkan/vulkan_context.hpp"
#include "../meshing/mesher.hpp"
#include "../networking/session.hpp"
#include "../world/block_def.hpp"
#include "../world/chunk_store.hpp"
#include "renderer.hpp"

namespace obsidian {

struct AppConfig {
    uint64_t seed = 0x4F6273696469616eULL;
    int32_t demo_radius_chunks = 2;
    int32_t demo_ticks = 200;
    bool creative = true;
    bool export_snapshot = false;
    std::string snapshot_path = "preview/snapshot.json";
    bool benchmark = false;
    int32_t benchmark_sections = 64;
    std::string shader_dir = "src/graphics/shaders";
    std::string bridge_host = "127.0.0.1";
    uint16_t bridge_port = 19132;
    double bridge_seconds = 30.0;
    std::string server_address;
    uint16_t server_port = 19132;
    std::string username = "ObsidianPlayer";
};

class Application {
public:
    Application();
    ~Application();

    int run_headless_demo(const AppConfig& config);
    int run_windowed(const AppConfig& config);
    int run_bridge(const AppConfig& config);

    const BlockRegistry& blocks() const { return blocks_; }
    ChunkStore& store() { return store_; }
    const PlayerState& player() const { return player_; }
    const std::vector<MeshOutput>& last_meshes() const { return meshes_; }

private:
    void mesh_all_sections(const WorldSampler& sampler, int32_t dimension,
                           int32_t min_block_y, int32_t max_block_y);
    void export_snapshot(const AppConfig& config, const WorldSampler& sampler);
    std::unique_ptr<VulkanContext> make_vulkan_if_available(void* surface);

    BlockRegistry blocks_;
    ChunkStore store_;
    BiomeTintTable tints_;
    Mesher mesher_;
    PlayerSimulator simulator_;
    PlayerState player_{};
    PredictionHistory prediction_{256};
    EventBus bus_;
    ThreadPool thread_pool_;
    std::vector<MeshOutput> meshes_;
    std::unique_ptr<NullRenderer> null_renderer_;
    // GPU mesh cache for the windowed path: section key -> uploaded meshes.
    std::unordered_map<SubChunkKey, std::vector<GpuMesh>, SubChunkKeyHash> gpu_meshes_;
};

} // namespace obsidian
