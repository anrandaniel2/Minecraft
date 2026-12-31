#include "world/BlockRegistry.h"
#include "core/Log.h"

#include <algorithm>
#include <cctype>

namespace obsidian::world {
namespace {

std::string unqualified(const std::string& name) {
    size_t p = name.find(':');
    return p == std::string::npos ? name : name.substr(p + 1);
}

bool has(const std::string& s, const char* needle) {
    return s.find(needle) != std::string::npos;
}

uint32_t parseColor(const std::string& hex) {
    if (hex.size() < 7 || hex[0] != '#') return 0xffffffff;
    auto nibble = [](char c) -> uint32_t {
        if (c >= '0' && c <= '9') return uint32_t(c - '0');
        if (c >= 'a' && c <= 'f') return uint32_t(c - 'a' + 10);
        if (c >= 'A' && c <= 'F') return uint32_t(c - 'A' + 10);
        return 0;
    };
    return (0xffu << 24) | (nibble(hex[1]) << 20) | (nibble(hex[2]) << 16) |
           (nibble(hex[3]) << 12) | (nibble(hex[4]) << 8) |
           (nibble(hex[5]) << 4) | nibble(hex[6]);
}

std::string stateString(const nbt::Value& states, const char* key) {
    if (!states.is_object() || !states.contains(key)) return {};
    const auto& v = states.at(key);
    if (v.is_string()) return v.get<std::string>();
    if (v.is_number_integer()) return std::to_string(v.get<int64_t>());
    if (v.is_boolean()) return v.get<bool>() ? "true" : "false";
    return {};
}

} // namespace

BlockInfo BlockRegistry::classify(const net::BlockDefinition& def, uint32_t runtimeId) {
    BlockInfo info;
    info.name = def.name;
    info.states = def.states;
    std::string id = unqualified(def.name);
    std::string type = stateString(def.states, "type");
    std::string half = stateString(def.states, "minecraft:block_face");
    std::string shapeKey = stateString(def.states, "weirdo_direction");
    (void)shapeKey;
    (void)half;

    if (def.states.is_object()) {
        if (def.states.contains("minecraft:light_emission")) {
            info.lightEmission = uint8_t(std::clamp<int>(
                int(def.states.at("minecraft:light_emission").get<int64_t>()), 0, 15));
        }
        if (def.states.contains("color")) {
            info.tintRgb = parseColor(def.states.at("color").get<std::string>());
        }
    }

    info.shape = BlockShape::FullCube;
    info.opaque = true;
    info.solid = true;

    if (id == "air" || id == "cave_air" || id == "void_air") {
        info.shape = BlockShape::Air; info.opaque = false; info.solid = false;
    } else if (has(id, "water") || id == "lava" || id == "flowing_lava") {
        info.shape = BlockShape::Liquid;
        info.opaque = false; info.solid = false; info.translucent = true; info.renderLayer = 2;
    } else if (id == "fire" || id == "soul_fire") {
        info.shape = BlockShape::Fire;
        info.opaque = false; info.solid = false; info.cutout = true; info.renderLayer = 1;
        info.lightEmission = 15;
    } else if (has(id, "torch") || id == "soul_torch" || id == "end_rod") {
        info.shape = BlockShape::Torch;
        info.opaque = false; info.solid = false; info.cutout = true; info.renderLayer = 1;
        info.lightEmission = 14;
    } else if (has(id, "slab")) {
        bool upper = stateString(def.states, "upper_block_bit") == "true" ||
                     type == "top" || type == "upper" ||
                     stateString(def.states, "minecraft:vertical_half") == "top";
        info.shape = upper ? BlockShape::SlabUpper : BlockShape::SlabLower;
    } else if (has(id, "stairs")) {
        info.shape = BlockShape::Stairs;
    } else if (has(id, "fence_gate") || has(id, "fence")) {
        info.shape = BlockShape::Fence;
        info.opaque = false;
    } else if (has(id, "wall")) {
        info.shape = BlockShape::Wall;
        info.opaque = false;
    } else if (has(id, "button")) {
        info.shape = BlockShape::Button;
        info.opaque = false; info.solid = false;
    } else if (has(id, "pressure_plate")) {
        info.shape = BlockShape::PressurePlate;
        info.opaque = false; info.solid = false;
    } else if (id == "cactus" || id == "bamboo") {
        info.shape = BlockShape::Cactus;
        info.opaque = false;
    } else if (has(id, "glass") || id == "ice" || id == "packed_ice" || id == "blue_ice" ||
               id == "slime_block" || id == "honey_block" || id == "barrier" ||
               has(id, "stained_glass") || has(id, "ice") || id == "frosted_ice" ||
               id == "beacon" || id == "portal" || id == "end_portal" || id == "nether_portal") {
        info.shape = BlockShape::Glass;
        info.opaque = false; info.translucent = true; info.renderLayer = 2;
    } else if (id == "short_grass" || id == "tall_grass" || id == "fern" || id == "large_fern" ||
               id == "dead_bush" || id == "dandelion" || id == "poppy" || has(id, "flower") ||
               has(id, "sapling") || id == "vine" || id == "sugar_cane" || id == "cobweb" ||
               id == "sea_pickle" || has(id, "_roots") || has(id, "coral") ||
               (has(id, "mushroom") && !has(id, "mushroom_block")) ||
               id == "torchflower" || id == "pitcher_plant" || id == "lily_pad" ||
               has(id, "sea_grass") || has(id, "kelp") || id == "glow_lichen" ||
               id == "sculk_tendril" || id == "sculk_vein") {
        info.shape = BlockShape::Cross;
        info.opaque = false; info.solid = false; info.cutout = true; info.renderLayer = 1;
    } else if (has(id, "leaves") || has(id, "trapdoor") || has(id, "door") ||
               has(id, "sign") || has(id, "banner") || has(id, "bed") || has(id, "rail") ||
               has(id, "candle") || id == "chain" || has(id, "lantern") ||
               id == "amethyst_cluster" || id == "spore_blossom" ||
               has(id, "azalea") || id == "frosted_ice") {
        info.shape = BlockShape::FullCube;
        info.opaque = false; info.solid = false; info.cutout = true; info.renderLayer = 1;
    }

    // Light-emitting blocks from actual Minecraft block names.
    if (id == "glowstone" || id == "shroomlight" || id == "sea_lantern" ||
        has(id, "lantern") || id == "magma_block" || id == "crying_obsidian" ||
        id == "redstone_lamp" || id == "ochre_froglight" || id == "verdant_froglight" ||
        id == "pearlescent_froglight" || id == "light_block" || id == "jack_o_lantern" ||
        id == "end_rod" || has(id, "candle")) {
        if (info.lightEmission == 0) info.lightEmission = 15;
    }
    if (info.states.contains("minecraft:block_light_emission")) {
        info.lightEmission = uint8_t(std::clamp<int>(
            int(info.states.at("minecraft:block_light_emission").get<int64_t>()), 0, 15));
    }
    (void)runtimeId;
    return info;
}

void BlockRegistry::initialize(const std::vector<net::BlockDefinition>& palette) {
    blocks_.clear();
    byName_.clear();
    byIdentity_.clear();
    blocks_.reserve(palette.size());
    airRuntimeId_ = 0;
    for (uint32_t i = 0; i < palette.size(); ++i) {
        BlockInfo bi = classify(palette[i], i);
        blocks_.push_back(std::move(bi));
        const std::string& name = palette[i].name;
        if (!byName_.count(name)) byName_[name] = i;
        if (name == "minecraft:air") airRuntimeId_ = i;
        std::string ident = name + "|" + (palette[i].states.is_object() ? palette[i].states.dump() : "");
        byIdentity_[ident] = i;
    }
    Log::info("Block palette loaded: " + std::to_string(blocks_.size()) +
              " states, air runtime ID " + std::to_string(airRuntimeId_));
}

const BlockInfo& BlockRegistry::info(uint32_t runtimeId) const {
    static const BlockInfo kUnknown = [] { BlockInfo b; b.name = "minecraft:air"; b.shape = BlockShape::Air; b.opaque = false; b.solid = false; return b; }();
    return runtimeId < blocks_.size() ? blocks_[runtimeId] : kUnknown;
}

uint32_t BlockRegistry::runtimeIdFor(const std::string& name) const {
    auto it = byName_.find(name);
    return it == byName_.end() ? airRuntimeId_ : it->second;
}

uint32_t BlockRegistry::runtimeIdFor(const nbt::Value& compound) const {
    if (!compound.is_object() || !compound.contains("name")) return airRuntimeId_;
    std::string name = compound.at("name").get<std::string>();
    std::string ident = name + "|" + (compound.contains("states") ? compound.at("states").dump() : "");
    auto it = byIdentity_.find(ident);
    if (it != byIdentity_.end()) return it->second;
    return runtimeIdFor(name);
}

} // namespace obsidian::world
