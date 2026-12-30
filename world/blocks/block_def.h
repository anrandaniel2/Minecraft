// =============================================================================
// OBSIDIAN - Block definitions & rendering/classification traits
// -----------------------------------------------------------------------------
// A runtime block-state id (the integer that flows over the wire) maps to a
// BlockDef describing collision, light, and how the terrain mesher should treat
// its faces. The renderer never special-cases by string; it reads these traits.
// =============================================================================
#pragma once

#include <cstdint>
#include <string>

namespace obsidian::world {

// Transparency class drives face-culling and which render path a block uses.
enum class Transparency : uint8_t {
    Opaque,     // stone, dirt: fully occludes neighbors, opaque lighting
    Transparent,// glass: alpha-blended, renders against itself
    Cutout,     // leaves, fences: alpha-tested, renders against itself
    Liquid,     // water/lava: fluid path
    Air,        // no geometry
};

enum class RenderShape : uint8_t {
    Cube,       // full 1x1x1 cube (most blocks)
    Liquid,     // fluid volume
    Cross,      // X-shaped plant (grass, flowers, saplings)
    None,       // air / structure void
};

// Which biome-derived color modulates the block's texture (grass/leaves/water).
enum class TintKind : uint8_t { None, Grass, Foliage, Water };

struct BlockDef {
    uint32_t runtimeId = 0;
    std::string name;          // "minecraft:stone"
    Transparency transparency = Transparency::Opaque;
    RenderShape shape = RenderShape::Cube;
    bool solid = true;         // participates in collision
    bool opaque = true;        // blocks skylight & hides neighbor faces
    bool liquid = false;
    bool air = false;
    bool renderable = true;    // has geometry to mesh
    uint8_t lightEmission = 0; // 0..15
    uint8_t lightOpacity = 15;  // 0..15 (15 = fully opaque)
    float hardness = 1.0f;
    TintKind tint = TintKind::None; // biome modulation applied by the mesher

    bool isAir() const { return air; }
    bool isLiquid() const { return liquid; }
    bool isSolid() const { return solid; }
    bool isOpaque() const { return opaque; }
    bool isRenderable() const { return renderable; }
};

// Server-provided palette entry: maps a runtime id to a block name + raw state
// map. Obsidian parses these to populate the registry at session start.
struct RuntimeBlock {
    uint32_t runtimeId = 0;
    std::string name;
    // Optional raw state string (serialized "key=value,...") kept for tooling;
    // geometry is driven by `name` + the trait tables below.
    std::string states;
};

} // namespace obsidian::world
