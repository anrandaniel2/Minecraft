#include "world/block.h"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace obsidian {
namespace {
BlockDefinition make(std::uint32_t id, const char* name, bool solid, bool transparent,
                     bool liquid, bool replaceable, float hardness, std::uint8_t light,
                     std::uint8_t red, std::uint8_t green, std::uint8_t blue) {
    return {id, name, solid, transparent, liquid, replaceable, hardness, light, red, green, blue};
}
std::string normalize_name(std::string name) {
    if (name.rfind("minecraft:", 0) != 0) name = "minecraft:" + name;
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return name;
}
} // namespace

const BlockRegistry& BlockRegistry::instance() {
    static const BlockRegistry registry;
    return registry;
}

BlockRegistry::BlockRegistry() {
    definitions_ = {
        make(0, "minecraft:air", false, true, false, true, 0, 0, 0, 0, 0),
        make(1, "minecraft:stone", true, false, false, false, 1.5f, 0, 128, 128, 128),
        make(2, "minecraft:grass_block", true, false, false, false, 0.6f, 0, 95, 159, 53),
        make(3, "minecraft:dirt", true, false, false, false, 0.5f, 0, 134, 96, 67),
        make(4, "minecraft:cobblestone", true, false, false, false, 2.0f, 0, 112, 112, 112),
        make(5, "minecraft:sand", true, false, false, false, 0.5f, 0, 219, 207, 163),
        make(6, "minecraft:water", false, true, true, true, 100.0f, 0, 45, 105, 255),
        make(7, "minecraft:oak_log", true, false, false, false, 2.0f, 0, 109, 83, 48),
        make(8, "minecraft:oak_leaves", true, true, false, false, 0.2f, 0, 55, 125, 45),
        make(9, "minecraft:oak_planks", true, false, false, false, 2.0f, 0, 162, 130, 78),
        make(10, "minecraft:glass", true, true, false, false, 0.3f, 0, 190, 225, 235),
        make(11, "minecraft:bedrock", true, false, false, false, 999.0f, 0, 45, 45, 45),
        make(12, "minecraft:snow_block", true, false, false, false, 0.2f, 0, 245, 250, 255),
        make(13, "minecraft:ice", true, true, false, false, 0.5f, 0, 145, 190, 230),
        make(14, "minecraft:lava", false, true, true, true, 100.0f, 15, 255, 100, 20),
        make(15, "minecraft:crafting_table", true, false, false, false, 2.5f, 0, 145, 105, 55),
        make(16, "minecraft:chest", true, false, false, false, 2.5f, 0, 165, 125, 55),
        make(17, "minecraft:gravel", true, false, false, false, 0.6f, 0, 125, 125, 125),
        make(18, "minecraft:gold_ore", true, false, false, false, 3.0f, 0, 145, 125, 75),
        make(19, "minecraft:iron_ore", true, false, false, false, 3.0f, 0, 135, 125, 115),
        make(20, "minecraft:coal_ore", true, false, false, false, 3.0f, 0, 80, 80, 80),
        make(21, "minecraft:bricks", true, false, false, false, 2.0f, 0, 150, 75, 65),
        make(22, "minecraft:glowstone", true, false, false, false, 0.3f, 15, 255, 220, 130),
        make(23, "minecraft:torch", false, true, false, true, 0.0f, 14, 255, 190, 70),
        make(24, "minecraft:tnt", true, false, false, false, 0.0f, 0, 220, 70, 60),
        make(25, "minecraft:obsidian", true, false, false, false, 50.0f, 0, 35, 25, 55),
        make(26, "minecraft:netherrack", true, false, false, false, 0.4f, 0, 100, 45, 45),
        make(27, "minecraft:end_stone", true, false, false, false, 0.3f, 0, 220, 220, 160)
    };
}

const BlockDefinition* BlockRegistry::get(std::uint32_t id) const {
    const auto it = std::find_if(definitions_.begin(), definitions_.end(), [id](const auto& definition) {
        return definition.id == id;
    });
    return it == definitions_.end() ? nullptr : &*it;
}

const BlockDefinition* BlockRegistry::get(const std::string& name) const {
    const auto normalized = normalize_name(name);
    const auto it = std::find_if(definitions_.begin(), definitions_.end(), [&](const auto& definition) {
        return normalized == definition.name;
    });
    return it == definitions_.end() ? nullptr : &*it;
}

std::uint32_t BlockRegistry::id_from_name(const std::string& name) const {
    const auto* definition = get(name);
    return definition ? definition->id : 0;
}

std::uint32_t BlockRegistry::from_legacy(std::uint32_t id, std::uint8_t data) const {
    // The legacy numeric IDs are translated at the boundary; packed modern storage never uses this table.
    switch (id) {
    case 1: return data == 1 ? 5 : data == 2 ? 18 : data == 3 ? 19 : data == 4 ? 20 : 1;
    case 2: return 3;
    case 3: return 2;
    case 4: return 4;
    case 5: return 9;
    case 6: return 7;
    case 7: return 7;
    case 8: return 8;
    case 9: return 8;
    case 10: return 6;
    case 11: return 6;
    case 12: return 5;
    case 13: return 5;
    case 14: return 11;
    case 15: return 12;
    case 16: return 13;
    case 17: return 9;
    case 20: return 15;
    case 21: return 16;
    case 22: return 17;
    case 24: return 21;
    case 41: return 22;
    case 49: return 23;
    case 46: return 24;
    case 49 + 100: return 25;
    case 87: return 26;
    case 121: return 27;
    default: return 0;
    }
}

} // namespace obsidian
