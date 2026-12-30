// OBSIDIAN - Biome registry implementation.
#include "world/biomes/biome.h"

namespace obsidian::world {

BiomeRegistry& BiomeRegistry::instance() {
    static BiomeRegistry inst;
    return inst;
}

uint32_t BiomeRegistry::registerBiome(const BiomeDef& def) {
    byId_[(uint32_t)def.id] = def;
    if ((uint32_t)def.id >= nextId_) nextId_ = (uint32_t)def.id + 1;
    return (uint32_t)def.id;
}

const BiomeDef* BiomeRegistry::byId(uint32_t id) const {
    auto it = byId_.find(id);
    return it == byId_.end() ? nullptr : &it->second;
}

const BiomeDef& BiomeRegistry::byIdOrPlains(uint32_t id) const {
    static BiomeDef plains;
    auto it = byId_.find(id);
    if (it == byId_.end()) return plains;
    return it->second;
}

void BiomeRegistry::loadDefaults() {
    struct S { BiomeId id; const char* name; float t; float d; uint32_t grass; uint32_t fol; uint32_t water; bool snow; };
    static const S specs[] = {
        {BiomeId::Ocean,          "ocean",          0.5f, 0.5f, 0x7c9c5a, 0x5f9b42, 0x44aff5, false},
        {BiomeId::Plains,         "plains",         0.8f, 0.4f, 0x8fbf5c, 0x69b04c, 0x44aff5, false},
        {BiomeId::Desert,         "desert",         2.0f, 0.0f, 0x9eb35a, 0xaeae5a, 0x44aff5, false},
        {BiomeId::Mountains,      "mountains",      0.2f, 0.3f, 0x6b9c5a, 0x4f9b42, 0x44aff5, false},
        {BiomeId::Forest,         "forest",         0.7f, 0.8f, 0x5fbf3f, 0x3f9b32, 0x44aff5, false},
        {BiomeId::Taiga,          "taiga",          0.25f,0.8f, 0x5c9c4a, 0x3f7f32, 0x44aff5, false},
        {BiomeId::SnowyTundra,    "snowy_tundra",  -0.5f,0.5f, 0xc6d6d6, 0xc6d6d6, 0x44aff5, true},
        {BiomeId::Jungle,         "jungle",         0.95f,0.9f, 0x3fbf3f, 0x2f9b32, 0x44aff5, false},
        {BiomeId::Savanna,        "savanna",        1.2f, 0.0f, 0x9eb35a, 0x9eae5a, 0x44aff5, false},
        {BiomeId::IceSpikes,      "ice_spikes",    -0.5f,0.5f, 0xc6d6d6, 0xc6d6d6, 0x44aff5, true},
        {BiomeId::Mesa,           "mesa",           2.0f, 0.0f, 0x9e7b3f, 0x8e6b2f, 0x44aff5, false},
        {BiomeId::Beach,          "beach",          0.8f, 0.4f, 0xc6c66a, 0xb6b65a, 0x44aff5, false},
        {BiomeId::River,          "river",          0.5f, 0.5f, 0x7c9c5a, 0x5f9b42, 0x44aff5, false},
        {BiomeId::Swamp,          "swamp",          0.8f, 0.9f, 0x5c9c4a, 0x4f7f32, 0x4e7f4e, false},
        {BiomeId::BirchForest,    "birch_forest",   0.6f, 0.6f, 0x7fbf3f, 0x5f9b32, 0x44aff5, false},
        {BiomeId::DarkForest,     "dark_forest",    0.7f, 0.8f, 0x4f9b3f, 0x3f7f32, 0x44aff5, false},
        {BiomeId::MushroomFields, "mushroom_fields",0.9f, 1.0f, 0x9c9c5a, 0x7f7f3f, 0x44aff5, false},
        {BiomeId::NetherWastes,   "nether_wastes",  2.0f, 0.0f, 0x7c6a5a, 0x6a5a4a, 0x44aff5, false},
        {BiomeId::TheEnd,         "the_end",        0.5f, 0.5f, 0x7c9c5a, 0x5f9b42, 0x44aff5, false},
        {BiomeId::WarmOcean,      "warm_ocean",     0.5f, 0.5f, 0x7c9c5a, 0x5f9b42, 0x46b3f5, false},
        {BiomeId::LukewarmOcean,  "lukewarm_ocean", 0.5f, 0.5f, 0x7c9c5a, 0x5f9b42, 0x44aff5, false},
        {BiomeId::ColdOcean,      "cold_ocean",     0.5f, 0.5f, 0x7c9c5a, 0x5f9b42, 0x3f9fd6, false},
        {BiomeId::FrozenOcean,    "frozen_ocean",   0.5f, 0.5f, 0xc6d6d6, 0xc6d6d6, 0x3f9fd6, true},
    };
    if (!byId_.empty()) return;
    for (const auto& s : specs) {
        BiomeDef d;
        d.id = s.id; d.name = s.name; d.temperature = s.t; d.downfall = s.d;
        d.grassColor = s.grass; d.foliageColor = s.fol; d.waterColor = s.water;
        d.snowy = s.snow;
        registerBiome(d);
    }
}

} // namespace obsidian::world
