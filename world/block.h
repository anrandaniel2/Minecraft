#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace obsidian {

struct BlockPos {
    int x = 0;
    int y = 0;
    int z = 0;
    bool operator==(const BlockPos&) const = default;
};

struct BlockDefinition {
    std::uint32_t id = 0;
    const char* name = "minecraft:air";
    bool solid = false;
    bool transparent = true;
    bool liquid = false;
    bool replaceable = true;
    float hardness = 0.0f;
    std::uint8_t light = 0;
    std::uint8_t red = 0;
    std::uint8_t green = 0;
    std::uint8_t blue = 0;
};

class BlockRegistry {
public:
    static const BlockRegistry& instance();
    const BlockDefinition* get(std::uint32_t id) const;
    const BlockDefinition* get(const std::string& name) const;
    std::uint32_t id_from_name(const std::string& name) const;
    std::uint32_t from_legacy(std::uint32_t id, std::uint8_t data) const;
    const std::vector<BlockDefinition>& definitions() const { return definitions_; }

private:
    BlockRegistry();
    std::vector<BlockDefinition> definitions_;
};

inline bool is_solid(std::uint32_t id) {
    const auto* definition = BlockRegistry::instance().get(id);
    return definition && definition->solid;
}
inline bool is_liquid(std::uint32_t id) {
    const auto* definition = BlockRegistry::instance().get(id);
    return definition && definition->liquid;
}
inline bool is_transparent(std::uint32_t id) {
    const auto* definition = BlockRegistry::instance().get(id);
    return !definition || definition->transparent;
}

} // namespace obsidian
