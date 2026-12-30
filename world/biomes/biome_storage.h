// =============================================================================
// OBSIDIAN - Per-section biome storage (4x4x4 cells)
// =============================================================================
#pragma once

#include "world/chunks/packed_storage.h"

namespace obsidian::world {

// A 4x4x4 biome lattice per 16x16x16 section. Mirrors the Bedrock subchunk
// biome format exactly (Palette<64>), so it serializes/deserializes directly.
using SectionBiomes = BiomeStorage;

} // namespace obsidian::world
