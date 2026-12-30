// =============================================================================
// OBSIDIAN - Biome definitions
// -----------------------------------------------------------------------------
// Biomes carry climate + tint data used for grass/foliage coloring and weather.
// As with blocks, the runtime receives a palette of biome ids at session start;
// this table supplies offline defaults and a mapping to tint colors.
// =============================================================================
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>

namespace obsidian::world {

enum class BiomeId : uint32_t {
    Ocean = 0,
    Plains = 1,
    Desert = 2,
    Mountains = 3,
    Forest = 4,
    Taiga = 5,
    SnowyTundra = 6,
    Jungle = 7,
    Savanna = 8,
    IceSpikes = 9,
    Mesa = 10,
    Beach = 11,
    StoneShore = 12,
    River = 13,
    SnowyMountains = 14,
    Swamp = 15,
    BirchForest = 16,
    DarkForest = 17,
    MushroomFields = 18,
    NetherWastes = 19,
    TheEnd = 20,
    WarmOcean = 21,
    LukewarmOcean = 22,
    ColdOcean = 23,
    FrozenOcean = 24,
};

struct BiomeDef {
    BiomeId id = BiomeId::Plains;
    std::string name;
    float temperature = 0.8f;
    float downfall = 0.4f;
    uint32_t grassColor = 0x7c9c5a;   // default green
    uint32_t foliageColor = 0x5f9b42;
    uint32_t waterColor = 0x44aff5;
    bool snowy = false;
};

class BiomeRegistry {
public:
    static BiomeRegistry& instance();

    uint32_t registerBiome(const BiomeDef& def);
    const BiomeDef* byId(uint32_t id) const;
    const BiomeDef& byIdOrPlains(uint32_t id) const;
    void loadDefaults();

private:
    BiomeRegistry() = default;
    std::unordered_map<uint32_t, BiomeDef> byId_;
    uint32_t nextId_ = 0;
};

} // namespace obsidian::world
