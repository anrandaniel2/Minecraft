// OBSIDIAN - Block registry implementation.
#include "world/blocks/block_registry.h"
#include <algorithm>
#include <sstream>

namespace obsidian::world {

BlockRegistry& BlockRegistry::instance() {
    static BlockRegistry inst;
    return inst;
}

uint32_t BlockRegistry::registerBlock(const std::string& name, const BlockDef& def) {
    std::lock_guard<std::mutex> g(mtx_);
    auto it = byName_.find(name);
    if (it != byName_.end()) return it->second;
    uint32_t id = nextId_++;
    BlockDef d = def;
    d.runtimeId = id;
    d.name = name;
    if (byId_.size() <= id) byId_.resize(id + 1);
    byId_[id] = d;
    byName_[name] = id;
    return id;
}

uint32_t BlockRegistry::runtimeId(const std::string& name) const {
    std::lock_guard<std::mutex> g(mtx_);
    auto it = byName_.find(name);
    return it == byName_.end() ? 0 : it->second;
}

const BlockDef* BlockRegistry::byId(uint32_t id) const {
    std::lock_guard<std::mutex> g(mtx_);
    if (id >= byId_.size()) return nullptr;
    return &byId_[id];
}

const BlockDef& BlockRegistry::byIdOrAir(uint32_t id) const {
    static BlockDef airDef;
    std::lock_guard<std::mutex> g(mtx_);
    if (id >= byId_.size()) return airDef;
    return byId_[id];
}

std::unordered_map<std::string, std::string> BlockRegistry::parseStates(const std::string& raw) {
    std::unordered_map<std::string, std::string> out;
    if (raw.empty()) return out;
    std::istringstream ss(raw);
    std::string kv;
    while (std::getline(ss, kv, ',')) {
        auto eq = kv.find('=');
        if (eq == std::string::npos) continue;
        out[kv.substr(0, eq)] = kv.substr(eq + 1);
    }
    return out;
}

void BlockRegistry::applyRuntimePalette(const std::vector<RuntimeBlock>& entries) {
    for (const auto& e : entries) {
        BlockDef def;
        def.runtimeId = e.runtimeId;
        def.name = e.name;
        // Default classification by name; the trait table in loadDefaults()
        // already covers most; this just records server-provided names and lets
        // gameplay apply per-name traits.
        std::string base = e.name;
        // Heuristic classification (matches the default trait table policy).
        if (base == "minecraft:air" || base.empty()) {
            def.air = true; def.solid = false; def.opaque = false;
            def.renderable = false; def.transparency = Transparency::Air;
            def.lightOpacity = 0;
        } else if (base.find("water") != std::string::npos ||
                   base.find("lava") != std::string::npos) {
            def.liquid = true; def.solid = false; def.opaque = false;
            def.renderable = true; def.transparency = Transparency::Liquid;
            def.shape = RenderShape::Liquid; def.lightOpacity = 2;
        } else if (base.find("glass") != std::string::npos) {
            def.transparency = Transparency::Transparent; def.opaque = false;
            def.lightOpacity = 0;
        } else if (base.find("leaves") != std::string::npos ||
                   base.find("fence") != std::string::npos ||
                   base.find("iron_bars") != std::string::npos) {
            def.transparency = Transparency::Cutout; def.opaque = false;
            def.lightOpacity = 0;
        }
        // Insert/overwrite by runtime id.
        {
            std::lock_guard<std::mutex> g(mtx_);
            if (byId_.size() <= e.runtimeId) byId_.resize(e.runtimeId + 1);
            byId_[e.runtimeId] = def;
            byName_[e.name] = e.runtimeId;
            if (e.runtimeId >= nextId_) nextId_ = e.runtimeId + 1;
        }
    }
}

void BlockRegistry::loadDefaults() {
    // Build a representative, behaviorally-correct default palette. The server's
    // runtime palette supersedes these at session start; this set lets the
    // client run and be tested offline.
    struct Spec { const char* name; Transparency t; bool solid; bool opaque;
                  bool liquid; bool air; uint8_t emit; uint8_t opac; float hard; };
    static const Spec specs[] = {
        {"minecraft:air",               Transparency::Air,      false, false, false, true,  0,  0, 0.0f},
        {"minecraft:stone",             Transparency::Opaque,   true,  true,  false, false, 0, 15, 1.5f},
        {"minecraft:granite",           Transparency::Opaque,   true,  true,  false, false, 0, 15, 1.5f},
        {"minecraft:dirt",              Transparency::Opaque,   true,  true,  false, false, 0, 15, 0.5f},
        {"minecraft:grass_block",       Transparency::Opaque,   true,  true,  false, false, 0, 15, 0.6f},
        {"minecraft:grass",             Transparency::Cutout,   false, false, false, false, 0,  0, 0.0f},
        {"minecraft:dandelion",         Transparency::Cutout,   false, false, false, false, 0,  0, 0.0f},
        {"minecraft:poppy",             Transparency::Cutout,   false, false, false, false, 0,  0, 0.0f},
        {"minecraft:oak_sapling",       Transparency::Cutout,   false, false, false, false, 0,  0, 0.0f},
        {"minecraft:podzol",            Transparency::Opaque,   true,  true,  false, false, 0, 15, 0.6f},
        {"minecraft:mycelium",          Transparency::Opaque,   true,  true,  false, false, 0, 15, 0.6f},
        {"minecraft:coarse_dirt",       Transparency::Opaque,   true,  true,  false, false, 0, 15, 0.5f},
        {"minecraft:sand",              Transparency::Opaque,   true,  true,  false, false, 0, 15, 0.5f},
        {"minecraft:red_sand",          Transparency::Opaque,   true,  true,  false, false, 0, 15, 0.5f},
        {"minecraft:gravel",            Transparency::Opaque,   true,  true,  false, false, 0, 15, 0.6f},
        {"minecraft:bedrock",           Transparency::Opaque,   true,  true,  false, false, 0, 15, -1.0f},
        {"minecraft:glass",             Transparency::Transparent, true, false, false, false, 0, 0, 0.3f},
        {"minecraft:white_stained_glass", Transparency::Transparent, true, false, false, false, 0, 0, 0.3f},
        {"minecraft:oak_leaves",        Transparency::Cutout,   true,  false, false, false, 0, 0, 0.2f},
        {"minecraft:spruce_leaves",     Transparency::Cutout,   true,  false, false, false, 0, 0, 0.2f},
        {"minecraft:oak_log",           Transparency::Opaque,   true,  true,  false, false, 0, 15, 2.0f},
        {"minecraft:spruce_log",        Transparency::Opaque,   true,  true,  false, false, 0, 15, 2.0f},
        {"minecraft:oak_planks",        Transparency::Opaque,   true,  true,  false, false, 0, 15, 2.0f},
        {"minecraft:cobblestone",       Transparency::Opaque,   true,  true,  false, false, 0, 15, 2.0f},
        {"minecraft:stone_bricks",      Transparency::Opaque,   true,  true,  false, false, 0, 15, 1.5f},
        {"minecraft:obsidian",          Transparency::Opaque,   true,  true,  false, false, 0, 15, 50.0f},
        {"minecraft:water",             Transparency::Liquid,   false, false, true,  false, 0, 2, 0.0f},
        {"minecraft:flowing_water",     Transparency::Liquid,   false, false, true,  false, 0, 2, 0.0f},
        {"minecraft:lava",              Transparency::Liquid,   false, false, true,  false, 15, 0, 0.0f},
        {"minecraft:flowing_lava",      Transparency::Liquid,   false, false, true,  false, 15, 0, 0.0f},
        {"minecraft:ice",               Transparency::Transparent, true, false, false, false, 0, 3, 0.5f},
        {"minecraft:snow_block",        Transparency::Opaque,   true,  true,  false, false, 0, 15, 0.2f},
        {"minecraft:snow",              Transparency::Cutout,   false, false, false, false, 0, 0, 0.1f},
        {"minecraft:torch",             Transparency::Cutout,   false, false, false, false, 14, 0, 0.0f},
        {"minecraft:glowstone",         Transparency::Opaque,   true,  true,  false, false, 15, 15, 0.3f},
        {"minecraft:gold_block",        Transparency::Opaque,   true,  true,  false, false, 0, 15, 3.0f},
        {"minecraft:iron_block",        Transparency::Opaque,   true,  true,  false, false, 0, 15, 5.0f},
        {"minecraft:diamond_block",     Transparency::Opaque,   true,  true,  false, false, 0, 15, 5.0f},
        {"minecraft:sandstone",         Transparency::Opaque,   true,  true,  false, false, 0, 15, 0.8f},
        {"minecraft:netherrack",        Transparency::Opaque,   true,  true,  false, false, 0, 15, 0.4f},
        {"minecraft:soul_sand",         Transparency::Opaque,   true,  true,  false, false, 0, 15, 0.5f},
        {"minecraft:clay",              Transparency::Opaque,   true,  true,  false, false, 0, 15, 0.6f},
        {"minecraft:terracotta",        Transparency::Opaque,   true,  true,  false, false, 0, 15, 0.6f},
        {"minecraft:bricks",            Transparency::Opaque,   true,  true,  false, false, 0, 15, 2.0f},
        {"minecraft:bookshelf",         Transparency::Opaque,   true,  true,  false, false, 0, 15, 1.5f},
        {"minecraft:oak_fence",         Transparency::Cutout,   true,  false, false, false, 0, 0, 2.0f},
        {"minecraft:iron_bars",         Transparency::Cutout,   true,  false, false, false, 0, 0, 5.0f},
        {"minecraft:tnt",               Transparency::Opaque,   true,  true,  false, false, 0, 15, 0.0f},
        {"minecraft:gold_ore",          Transparency::Opaque,   true,  true,  false, false, 0, 15, 3.0f},
        {"minecraft:iron_ore",          Transparency::Opaque,   true,  true,  false, false, 0, 15, 3.0f},
        {"minecraft:coal_ore",          Transparency::Opaque,   true,  true,  false, false, 0, 15, 3.0f},
        {"minecraft:diamond_ore",       Transparency::Opaque,   true,  true,  false, false, 0, 15, 3.0f},
        {"minecraft:emerald_ore",       Transparency::Opaque,   true,  true,  false, false, 0, 15, 3.0f},
        {"minecraft:redstone_block",    Transparency::Opaque,   true,  true,  false, false, 0, 15, 5.0f},
        {"minecraft:sandstone_stairs",  Transparency::Opaque,   true,  true,  false, false, 0, 15, 0.8f},
        {"minecraft:chest",             Transparency::Cutout,   true,  false, false, false, 0, 0, 2.5f},
        {"minecraft:crafting_table",    Transparency::Opaque,   true,  true,  false, false, 0, 15, 2.5f},
        {"minecraft:furnace",           Transparency::Opaque,   true,  true,  false, false, 0, 15, 3.5f},
        {"minecraft:redstone_torch",    Transparency::Cutout,   false, false, false, false, 7, 0, 0.0f},
        {"minecraft:lit_redstone_lamp", Transparency::Opaque,   true,  true,  false, false, 15, 15, 0.3f},
        {"minecraft:slime_block",       Transparency::Opaque,   true,  true,  false, false, 0, 15, 0.0f},
        {"minecraft:hay_block",         Transparency::Opaque,   true,  true,  false, false, 0, 15, 0.5f},
        {"minecraft:quartz_block",      Transparency::Opaque,   true,  true,  false, false, 0, 15, 0.8f},
        {"minecraft:prismarine",        Transparency::Opaque,   true,  true,  false, false, 0, 15, 1.5f},
        {"minecraft:magma_block",       Transparency::Opaque,   true,  true,  false, false, 0, 15, 0.5f},
        {"minecraft:end_stone",         Transparency::Opaque,   true,  true,  false, false, 0, 15, 3.0f},
        {"minecraft:purpur_block",      Transparency::Opaque,   true,  true,  false, false, 0, 15, 1.5f},
        {"minecraft:concrete",          Transparency::Opaque,   true,  true,  false, false, 0, 15, 1.8f},
        {"minecraft:barrier",           Transparency::Opaque,   true,  true,  false, false, 0, 15, -1.0f},
        // --- Items (non-block ids sharing the runtime-id space) --------------
        {"minecraft:stick",             Transparency::Air,      false, false, false, true,  0,  0, 0.0f},
        {"minecraft:wooden_pickaxe",    Transparency::Air,      false, false, false, true,  0,  0, 0.0f},
        {"minecraft:wooden_axe",        Transparency::Air,      false, false, false, true,  0,  0, 0.0f},
        {"minecraft:wooden_shovel",     Transparency::Air,      false, false, false, true,  0,  0, 0.0f},
        {"minecraft:wooden_sword",      Transparency::Air,      false, false, false, true,  0,  0, 0.0f},
        {"minecraft:coal",              Transparency::Air,      false, false, false, true,  0,  0, 0.0f},
        {"minecraft:iron_ingot",        Transparency::Air,      false, false, false, true,  0,  0, 0.0f},
        {"minecraft:gold_ingot",        Transparency::Air,      false, false, false, true,  0,  0, 0.0f},
        {"minecraft:diamond",           Transparency::Air,      false, false, false, true,  0,  0, 0.0f},
        {"minecraft:apple",             Transparency::Air,      false, false, false, true,  0,  0, 0.0f},
        {"minecraft:bread",             Transparency::Air,      false, false, false, true,  0,  0, 0.0f},
    };
    for (const auto& s : specs) {
        BlockDef d;
        d.transparency = s.t;
        d.solid = s.solid;
        d.opaque = s.opaque;
        d.liquid = s.liquid;
        d.air = s.air;
        d.renderable = !s.air;
        d.lightEmission = s.emit;
        d.lightOpacity = s.opac;
        d.hardness = s.hard;
        d.shape = s.liquid ? RenderShape::Liquid : (s.air ? RenderShape::None : RenderShape::Cube);
        registerBlock(s.name, d);
    }

    // Post-classification: cross-shaped plants and biome-tinted blocks.
    struct PostFix { const char* name; RenderShape shape; TintKind tint; };
    static const PostFix post[] = {
        {"minecraft:grass",        RenderShape::Cross, TintKind::Foliage},
        {"minecraft:dandelion",    RenderShape::Cross, TintKind::None},
        {"minecraft:poppy",        RenderShape::Cross, TintKind::None},
        {"minecraft:oak_sapling",  RenderShape::Cross, TintKind::None},
        {"minecraft:grass_block",  RenderShape::Cube,  TintKind::Grass},
        {"minecraft:oak_leaves",   RenderShape::Cube,  TintKind::Foliage},
        {"minecraft:spruce_leaves",RenderShape::Cube,  TintKind::Foliage},
        {"minecraft:water",        RenderShape::Liquid,TintKind::Water},
        {"minecraft:flowing_water",RenderShape::Liquid,TintKind::Water},
        {"minecraft:lava",         RenderShape::Liquid,TintKind::None},
        {"minecraft:flowing_lava", RenderShape::Liquid,TintKind::None},
    };
    for (const auto& p : post) {
        uint32_t id = runtimeId(p.name);
        if (id != 0) {
            BlockDef d = byIdOrAir(id);
            d.shape = p.shape;
            d.tint = p.tint;
            std::lock_guard<std::mutex> g(mtx_);
            if (id < byId_.size()) byId_[id] = d;
        }
    }
}

} // namespace obsidian::world
