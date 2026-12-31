#pragma once
#include "net/Packets.h"
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace obsidian::world {

enum class BlockShape : uint8_t {
    Air = 0,
    FullCube,
    SlabLower,
    SlabUpper,
    Stairs,
    Cross,       // two crossed quads (flowers, grass, saplings)
    Fence,       // post + selective connections
    Wall,
    Liquid,
    Cactus,      // inset sides
    Button,      // small plate
    PressurePlate,
    Torch,
    Fire,
    Glass,       // full cube with translucent faces
};

struct BlockInfo {
    std::string name;
    nbt::Value states;
    BlockShape shape = BlockShape::FullCube;
    uint8_t lightEmission = 0;
    uint32_t tintRgb = 0xffffffff; // biome tint or static color
    bool opaque = true;
    bool solid = true;
    bool cutout = false;
    bool translucent = false;
    uint8_t renderLayer = 0; // 0 opaque, 1 cutout, 2 translucent
};

class BlockRegistry {
public:
    void initialize(const std::vector<net::BlockDefinition>& palette);
    const BlockInfo& info(uint32_t runtimeId) const;
    uint32_t airRuntimeId() const { return airRuntimeId_; }
    uint32_t runtimeIdFor(const std::string& name) const;
    uint32_t runtimeIdFor(const nbt::Value& compound) const;
    size_t size() const { return blocks_.size(); }
    bool ready() const { return !blocks_.empty(); }

private:
    static BlockInfo classify(const net::BlockDefinition& def, uint32_t runtimeId);
    std::vector<BlockInfo> blocks_;
    std::unordered_map<std::string, uint32_t> byName_;
    std::unordered_map<std::string, uint32_t> byIdentity_;
    uint32_t airRuntimeId_ = 0;
};

} // namespace obsidian::world
