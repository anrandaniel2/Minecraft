#pragma once
// Canonical block definitions. A "canonical id" is Obsidian's own stable
// index into BlockRegistry (0 == air). Wire runtime ids (sequential or
// network-hash mode, decided by the server in StartGame) are resolved to
// canonical ids through BlockRegistry::resolve_network(); they are never
// used as storage keys directly, mirroring the reference client's
// registry-resolved palette values.
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "../engine/core/math.hpp"

namespace obsidian {

enum class TintKind : uint8_t { None, Grass, Foliage, Water };

struct BlockDef {
    std::string name;                 // "minecraft:grass_block"
    bool opaque = false;              // hides neighbouring faces
    bool solid = false;               // participates in collision
    bool liquid = false;
    bool replaceable = false;
    bool selectable = true;           // can be targeted by raycasts (liquids: false)
    bool culls_same_type = false;     // glass/ice: internal faces between equals culled
    bool climbable = false;           // ladders, vines, scaffolding
    uint8_t light_emission = 0;       // 0..15
    uint8_t light_opacity = 15;       // 0..15 attenuation per cell
    float friction = 0.6f;            // surface slipperiness (ice 0.98, soul sand 0.5)
    float hardness = 0.0f;            // mining time basis; <0 unbreakable, 0 instant
    uint8_t preferred_tool = 0;       // 0 hand, 1 pickaxe, 2 axe, 3 shovel, 4 sword/shears
    std::string sound_group = "stone";
    std::string geometry_name;        // custom pack geometry, empty = boxes below
    // Collision/mesh boxes in block-local [0,1] space. Empty with solid=true
    // means a full cube. Cross-shaped plants use is_cross instead.
    std::vector<Aabb> boxes;
    bool is_cross = false;            // diagonal-quad plants (tall grass, flowers)
    // Atlas tile ids per face: [NegX, PosX, NegY, PosY, NegZ, PosZ].
    std::array<uint32_t, 6> tiles{};
    TintKind tint = TintKind::None;
    uint32_t default_colour = 0xFFFFFFFFu; // ABGR fallback colour (debug/preview)
};

class BlockRegistry {
public:
    using NetworkHashOf = std::function<uint32_t(const std::string& name)>;

    BlockRegistry() { tile_id_for_name("air"); }

    // Registers a definition, returns its canonical id. Registering the
    // same name again replaces the definition in place (resource packs).
    uint32_t register_def(BlockDef def) {
        auto it = by_name_.find(def.name);
        if (it != by_name_.end()) {
            defs_[it->second] = std::move(def);
            return it->second;
        }
        uint32_t id = static_cast<uint32_t>(defs_.size());
        by_name_[def.name] = id;
        defs_.push_back(std::move(def));
        return id;
    }

    uint32_t canonical_id(const std::string& name) const {
        auto it = by_name_.find(name);
        return it == by_name_.end() ? air_id() : it->second;
    }
    bool known(const std::string& name) const { return by_name_.count(name) != 0; }
    const BlockDef& def(uint32_t canonical) const {
        static const BlockDef kAirFallback{};
        return canonical < defs_.size() ? defs_[canonical] : kAirFallback;
    }
    size_t size() const { return defs_.size(); }
    uint32_t air_id() const { return 0; }
    // (canonical id, name) for every registered block, for item building.
    std::vector<std::pair<uint32_t, std::string>> all_blocks() const {
        std::vector<std::pair<uint32_t, std::string>> out;
        for (uint32_t i = 1; i < defs_.size(); ++i) out.emplace_back(i, defs_[i].name);
        return out;
    }

    // --- network id resolution -------------------------------------------
    enum class IdMode : uint8_t { Sequential, Hashed };
    void set_id_mode(IdMode mode) { id_mode_ = mode; }
    IdMode id_mode() const { return id_mode_; }
    // Bindings arrive with StartGame (hashes) or are the sequential ids
    // themselves. Unknown network ids resolve to air, as vanilla does.
    void bind_network_hash(uint32_t canonical, uint32_t network_hash) {
        hash_to_canonical_[network_hash] = canonical;
    }
    uint32_t resolve_network(uint32_t network_id) const {
        if (id_mode_ == IdMode::Sequential) {
            return network_id < defs_.size() ? network_id : air_id();
        }
        auto it = hash_to_canonical_.find(network_id);
        return it == hash_to_canonical_.end() ? air_id() : it->second;
    }
    // Persistent (NBT palette) entries resolve by block name; state
    // variants become distinct defs through pack compilation.
    uint32_t resolve_persistent_name(const std::string& name) const {
        return canonical_id(name);
    }

    // --- atlas tiles -------------------------------------------------------
    uint32_t tile_id_for_name(const std::string& tile_name) {
        auto it = tile_by_name_.find(tile_name);
        if (it != tile_by_name_.end()) return it->second;
        uint32_t id = static_cast<uint32_t>(tile_names_.size());
        tile_by_name_[tile_name] = id;
        tile_names_.push_back(tile_name);
        return id;
    }
    const std::string& tile_name(uint32_t tile) const {
        static const std::string empty;
        return tile < tile_names_.size() ? tile_names_[tile] : empty;
    }
    size_t tile_count() const { return tile_names_.size(); }

    // Full-cube box of a definition (canonical empty-box fallback).
    static const Aabb& full_box() {
        static const Aabb box{{0, 0, 0}, {1, 1, 1}};
        return box;
    }
    int box_count(uint32_t canonical) const {
        const BlockDef& d = def(canonical);
        if (d.is_cross) return 0;
        return d.boxes.empty() ? 1 : static_cast<int>(d.boxes.size());
    }
    const Aabb& box_at(uint32_t canonical, int index) const {
        const BlockDef& d = def(canonical);
        if (!d.boxes.empty() && index >= 0 && index < static_cast<int>(d.boxes.size()))
            return d.boxes[static_cast<size_t>(index)];
        return full_box();
    }
    // Shape classification for meshing/collision fast paths.
    bool is_full_cube(uint32_t canonical) const {
        const BlockDef& d = def(canonical);
        return !d.is_cross && d.boxes.empty();
    }

private:
    std::vector<BlockDef> defs_;
    std::unordered_map<std::string, uint32_t> by_name_;
    std::unordered_map<uint32_t, uint32_t> hash_to_canonical_;
    IdMode id_mode_ = IdMode::Sequential;
    std::vector<std::string> tile_names_;
    std::unordered_map<std::string, uint32_t> tile_by_name_;
};

// Builds the builtin definition set used for offline play, tests and as
// defaults before any resource pack is applied. Tiles are interned names;
// pixel data comes from user-supplied packs at runtime (no assets ship).
BlockRegistry make_builtin_registry();

// Air network ids observed in both StartGame modes (reference constants).
inline constexpr uint32_t kSequentialAirNetworkId = 19888;
inline constexpr uint32_t kHashedAirNetworkId = 3690217760u;

} // namespace obsidian
