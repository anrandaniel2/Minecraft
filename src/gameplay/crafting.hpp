#pragma once
// Shaped and shapeless crafting over a 3x3 grid, plus a furnace map.
// Shaped matching trims empty border rows/columns of both the grid and
// the pattern. Ingredients may name an item or a simple tag
// ("planks" matches any *_planks item through the tag table).
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "items.hpp"

namespace obsidian {

struct Ingredient {
    uint32_t item = 0; // when tag empty
    std::string tag;
    uint8_t count = 1;
};

struct Recipe {
    bool shaped = false;
    // Shaped: rows of equal length using Ingredient per cell; empty cell = none.
    std::vector<std::vector<std::optional<Ingredient>>> pattern;
    // Shapeless: multiset of ingredients.
    std::vector<Ingredient> shapeless;
    ItemStack output;
};

class CraftingRegistry {
public:
    void add_recipe(Recipe recipe) { recipes_.push_back(std::move(recipe)); }
    void register_tag(const std::string& tag, std::vector<uint32_t> items) {
        tags_[tag] = std::move(items);
    }
    void add_furnace(uint32_t input_item, ItemStack output) { furnace_[input_item] = output; }

    // Tries every recipe against the 3x3 grid (row-major, empty = no item).
    std::optional<ItemStack> craft_from(
        const std::array<std::optional<ItemStack>, 9>& grid) const;
    std::optional<ItemStack> smelt(uint32_t item) const;
    size_t recipe_count() const { return recipes_.size(); }

private:
    bool ingredient_matches(const Ingredient& ing, const ItemStack& stack) const;
    std::vector<Recipe> recipes_;
    std::unordered_map<std::string, std::vector<uint32_t>> tags_;
    std::unordered_map<uint32_t, ItemStack> furnace_;
};

// Builtin recipe set (vanilla basics) resolved against the registries.
CraftingRegistry make_builtin_recipes(const ItemRegistry& items);

} // namespace obsidian
