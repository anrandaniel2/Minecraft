#pragma once
// Renderer boundary for headless accounting. The windowed path draws
// through VulkanContext directly; this interface exists so the demo can
// report exactly which meshes were submitted without a GPU present.
#include <cstdint>

namespace obsidian {

struct MeshOutput;

class IRenderer {
public:
    virtual ~IRenderer() = default;
    virtual void present(const MeshOutput& mesh) = 0;
};

class NullRenderer final : public IRenderer {
public:
    void present(const MeshOutput& mesh) override;
    uint64_t sections_presented = 0;
    uint64_t quads_presented = 0;
    uint64_t vertices_presented = 0;
};

} // namespace obsidian
