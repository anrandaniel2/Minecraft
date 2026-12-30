// =============================================================================
// OBSIDIAN - Items, inventory, hotbar & crafting
// -----------------------------------------------------------------------------
// ItemStacks (id + count + durability), a 36-slot player inventory with a 9-slot
// hotbar overlay, and a recipe book with shaped (patterned) and shapeless
// recipes evaluated against any NxN crafting grid.
// =============================================================================
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace obsidian::gameplay {

constexpr int kInventorySlots = 36;   // 0-8 hotbar, 9-35 main
constexpr int kHotbarSlots = 9;
constexpr int kMaxStackSize = 64;

struct ItemStack {
    uint32_t itemId = 0;   // 0 == empty (air)
    int32_t count = 0;
    int32_t durability = -1; // -1 = not damageable

    bool empty() const { return itemId == 0 || count <= 0; }
    bool operator==(const ItemStack& o) const {
        return itemId == o.itemId && count == o.count && durability == o.durability;
    }
};

class Inventory {
public:
    // Add with stacking; returns leftover count that did NOT fit.
    int add(const ItemStack& stack);
    // Remove up to `count` of `itemId` from any slot; returns removed amount.
    int remove(uint32_t itemId, int count);
    int count(uint32_t itemId) const;

    ItemStack& slot(int i) { return slots_[i]; }
    const ItemStack& slot(int i) const { return slots_[i]; }

    // Hotbar selection.
    int selected_hotbar() const { return selected_; }
    void select_hotbar(int i) { selected_ = i < 0 ? 0 : (i >= kHotbarSlots ? kHotbarSlots - 1 : i); }
    void cycle_hotbar(int delta) { selected_ = ((selected_ + delta) % kHotbarSlots + kHotbarSlots) % kHotbarSlots; }
    const ItemStack& held() const { return slots_[selected_]; }
    ItemStack& held() { return slots_[selected_]; }

private:
    ItemStack slots_[kInventorySlots]{};
    int selected_ = 0;
};

// --- Crafting ---------------------------------------------------------------

struct Ingredient {
    uint32_t itemId = 0;
    int32_t count = 1;
};

struct Recipe {
    std::string name;
    // Shaped: pattern rows using ' ' for empty; key maps letters to items.
    std::vector<std::string> pattern;
    std::unordered_map<char, Ingredient> key;
    // Shapeless: unordered ingredient list.
    std::vector<Ingredient> shapeless;
    ItemStack result;
    bool isShaped() const { return !pattern.empty(); }
};

class RecipeBook {
public:
    void add(Recipe r) { recipes_.push_back(std::move(r)); }
    const std::vector<Recipe>& all() const { return recipes_; }

    // Find the recipe matching an NxN grid of stacks (row-major).
    // Returns nullptr when nothing matches.
    const Recipe* match(const std::vector<ItemStack>& grid, int gridW) const;

    // Built-in vanilla-ish starter set (log->planks, planks->sticks, ...).
    void loadDefaults(uint32_t (*idOf)(const char*));

private:
    std::vector<Recipe> recipes_;
};

} // namespace obsidian::gameplay
