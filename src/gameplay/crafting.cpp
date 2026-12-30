#include "crafting.hpp"

#include <algorithm>

namespace obsidian {
namespace {

struct Box {
    int min_x = 3, min_y = 3, max_x = -1, max_y = -1;
    bool empty() const { return max_x < min_x; }
    int width() const { return max_x - min_x + 1; }
    int height() const { return max_y - min_y + 1; }
};

Box grid_box(const std::array<std::optional<ItemStack>, 9>& grid) {
    Box b;
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < 3; ++x) {
            const auto& cell = grid[static_cast<size_t>(y * 3 + x)];
            if (cell && !cell->empty()) {
                b.min_x = std::min(b.min_x, x);
                b.max_x = std::max(b.max_x, x);
                b.min_y = std::min(b.min_y, y);
                b.max_y = std::max(b.max_y, y);
            }
        }
    return b;
}

} // namespace

bool CraftingRegistry::ingredient_matches(const Ingredient& ing, const ItemStack& stack) const {
    if (stack.empty() || stack.count < ing.count) return false;
    if (!ing.tag.empty()) {
        auto it = tags_.find(ing.tag);
        if (it == tags_.end()) return false;
        return std::find(it->second.begin(), it->second.end(), stack.item) != it->second.end();
    }
    return stack.item == ing.item;
}

std::optional<ItemStack> CraftingRegistry::craft_from(
    const std::array<std::optional<ItemStack>, 9>& grid) const {
    Box box = grid_box(grid);
    if (box.empty()) return std::nullopt;
    for (const Recipe& recipe : recipes_) {
        if (recipe.shaped) {
            if (recipe.pattern.empty()) continue;
            int ph = static_cast<int>(recipe.pattern.size());
            int pw = static_cast<int>(recipe.pattern.front().size());
            if (pw != box.width() || ph != box.height()) continue;
            bool ok = true;
            for (int y = 0; y < ph && ok; ++y) {
                for (int x = 0; x < pw; ++x) {
                    const auto& cell = grid[static_cast<size_t>((box.min_y + y) * 3 + (box.min_x + x))];
                    const auto& want = recipe.pattern[static_cast<size_t>(y)][static_cast<size_t>(x)];
                    if (!want) {
                        if (cell && !cell->empty()) ok = false;
                    } else if (!cell || !ingredient_matches(*want, *cell)) {
                        ok = false;
                    }
                }
            }
            if (ok) return recipe.output;
        } else {
            // Shapeless multiset match: every requirement consumes a cell.
            std::array<bool, 9> used{};
            bool ok = true;
            for (const Ingredient& want : recipe.shapeless) {
                bool found = false;
                for (int i = 0; i < 9; ++i) {
                    if (used[static_cast<size_t>(i)]) continue;
                    const auto& cell = grid[static_cast<size_t>(i)];
                    if (cell && ingredient_matches(want, *cell)) {
                        used[static_cast<size_t>(i)] = true;
                        found = true;
                        break;
                    }
                }
                if (!found) { ok = false; break; }
            }
            if (!ok) continue;
            // No extra occupied cells allowed.
            for (int i = 0; i < 9; ++i) {
                const auto& cell = grid[static_cast<size_t>(i)];
                if (!used[static_cast<size_t>(i)] && cell && !cell->empty()) { ok = false; break; }
            }
            if (ok) return recipe.output;
        }
    }
    return std::nullopt;
}

std::optional<ItemStack> CraftingRegistry::smelt(uint32_t item) const {
    auto it = furnace_.find(item);
    return it == furnace_.end() ? std::nullopt : std::optional<ItemStack>(it->second);
}

CraftingRegistry make_builtin_recipes(const ItemRegistry& items) {
    CraftingRegistry reg;
    auto id = [&](const char* name) { return items.id_for(name); };
    auto stack = [&](const char* name, uint8_t count) {
        return ItemStack{id(name), count, 0};
    };
    auto ing = [&](const char* name) { return Ingredient{id(name), "", 1}; };
    auto ing_tag = [&](const char* tag) { return Ingredient{0, tag, 1}; };

    reg.register_tag("planks", {id("minecraft:oak_planks")});
    reg.register_tag("logs", {id("minecraft:oak_log")});

    // 1 log -> 4 planks (shapeless).
    reg.add_recipe(Recipe{false, {}, {ing_tag("logs")}, stack("minecraft:oak_planks", 4)});
    // 4 planks in 2x2 -> crafting table.
    reg.add_recipe(Recipe{true,
                          {{ing_tag("planks"), ing_tag("planks")},
                           {ing_tag("planks"), ing_tag("planks")}},
                          {}, stack("minecraft:crafting_table", 1)});
    reg.add_recipe(Recipe{true,
                          {{ing_tag("planks")}, {ing_tag("planks")}},
                          {}, stack("minecraft:stick", 4)});
    // Torches: coal over stick -> 4.
    reg.add_recipe(Recipe{true,
                          {{ing("minecraft:coal")}, {ing("minecraft:stick")}},
                          {}, stack("minecraft:torch", 4)});
    // Stone pickaxe.
    reg.add_recipe(Recipe{true,
                          {{ing("minecraft:cobblestone"), ing("minecraft:cobblestone"),
                            ing("minecraft:cobblestone")},
                           {std::nullopt, ing("minecraft:stick"), std::nullopt},
                           {std::nullopt, ing("minecraft:stick"), std::nullopt}},
                          {}, stack("minecraft:stone_pickaxe", 1)});
    // Wooden pickaxe.
    reg.add_recipe(Recipe{true,
                          {{ing_tag("planks"), ing_tag("planks"), ing_tag("planks")},
                           {std::nullopt, ing("minecraft:stick"), std::nullopt},
                           {std::nullopt, ing("minecraft:stick"), std::nullopt}},
                          {}, stack("minecraft:wooden_pickaxe", 1)});
    // Chest: planks ring.
    reg.add_recipe(Recipe{true,
                          {{ing_tag("planks"), ing_tag("planks"), ing_tag("planks")},
                           {ing_tag("planks"), std::nullopt, ing_tag("planks")},
                           {ing_tag("planks"), ing_tag("planks"), ing_tag("planks")}},
                          {}, stack("minecraft:chest", 1)});
    // Furnace: cobblestone ring.
    reg.add_recipe(Recipe{true,
                          {{ing("minecraft:cobblestone"), ing("minecraft:cobblestone"),
                            ing("minecraft:cobblestone")},
                           {ing("minecraft:cobblestone"), std::nullopt, ing("minecraft:cobblestone")},
                           {ing("minecraft:cobblestone"), ing("minecraft:cobblestone"),
                            ing("minecraft:cobblestone")}},
                          {}, stack("minecraft:furnace", 1)});

    reg.add_furnace(id("minecraft:cobblestone"), stack("minecraft:stone", 1));
    reg.add_furnace(id("minecraft:sand"), stack("minecraft:glass", 1));
    reg.add_furnace(id("minecraft:oak_log"), stack("minecraft:charcoal", 1));
    return reg;
}

} // namespace obsidian
