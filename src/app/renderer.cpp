#include "renderer.hpp"

#include "../meshing/mesher.hpp"

namespace obsidian {

void NullRenderer::present(const MeshOutput& mesh) {
    ++sections_presented;
    quads_presented += mesh.total_quads();
    vertices_presented += mesh.opaque.vertices.size() + mesh.translucent.vertices.size() +
                          mesh.liquid.vertices.size();
}

} // namespace obsidian
