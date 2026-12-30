#pragma once
// Item definitions and stacks. Items are registry-indexed like blocks;
// block-items reference their canonical block for placement.
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace obsidian {

struct ItemDef {
    std::string name; // "minecraft:stone_pickaxe"
    uint8_t max_stack = 64;
    uint8_t tool_class = 0; // 0 none, 1 pick, 2 axe, 3 shovel, 4 sword, 5 shears
    uint8_t tool_level = 0; // harvest tier
    float tool_speed = 1.0f;
    uint32_t block_id = 0; // canonical block when block_id_is_block
    bool is_block = false;
    int max_damage = 0; // 0 = not damageable
};

class ItemRegistry {
public:
    uint32_t register_def(ItemDef def) {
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
    uint32_t id_for(const std::string& name) const {
        auto it = by_name_.find(name);
        return it == by_name_.end() ? empty_id() : it->second;
    }
    const ItemDef& def(uint32_t id) const {
        static const ItemDef kEmpty{};
        return id < defs_.size() ? defs_[id] : kEmpty;
    }
    size_t size() const { return defs_.size(); }
    uint32_t empty_id() const { return 0; }

private:
    std::vector<ItemDef> defs_;
    std::unordered_map<std::string, uint32_t> by_name_;
};

struct ItemStack {
    uint32_t item = 0;
    uint8_t count = 0;
    uint16_t damage = 0;
    bool empty() const { return count == 0 || item == 0; }
    bool same_kind(const ItemStack& o) const {
        return item == o.item && damage == o.damage;
    }
};

// Builds builtin items; block items are created for every block in
// `block_names_with_ids` (canonical id -> name) pairs supplied by caller.
ItemRegistry make_builtin_items(
    const std::vector<std::pair<uint32_t, std::string>>& block_items);

} // namespace obsidian
