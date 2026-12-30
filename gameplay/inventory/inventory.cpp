// OBSIDIAN - Inventory & crafting implementation.
#include "gameplay/inventory/inventory.h"
#include "world/blocks/block_registry.h"

#include <algorithm>

namespace obsidian::gameplay {

int Inventory::add(const ItemStack& stack) {
    if (stack.empty()) return 0;
    int remaining = stack.count;
    // 1) Fill existing stacks of the same item (hotbar first for responsiveness).
    for (int pass = 0; pass < 2 && remaining > 0; ++pass) {
        for (int i = 0; i < kInventorySlots && remaining > 0; ++i) {
            if (pass == 0 && i < kHotbarSlots) continue; // second pass only
            if (pass == 1 && i >= kHotbarSlots) continue;
            ItemStack& s = slots_[i];
            if (!s.empty() && s.itemId == stack.itemId && s.durability == stack.durability &&
                s.count < kMaxStackSize) {
                int take = std::min(kMaxStackSize - s.count, remaining);
                s.count += take;
                remaining -= take;
            }
        }
    }
    // 2) Empty slots.
    for (int i = 0; i < kInventorySlots && remaining > 0; ++i) {
        ItemStack& s = slots_[i];
        if (s.empty()) {
            int take = std::min(kMaxStackSize, remaining);
            s = stack;
            s.count = take;
            remaining -= take;
        }
    }
    return remaining;
}

int Inventory::remove(uint32_t itemId, int count) {
    int removed = 0;
    for (int i = 0; i < kInventorySlots && removed < count; ++i) {
        ItemStack& s = slots_[i];
        if (s.empty() || s.itemId != itemId) continue;
        int take = std::min(s.count, count - removed);
        s.count -= take;
        removed += take;
        if (s.count <= 0) s = ItemStack{};
    }
    return removed;
}

int Inventory::count(uint32_t itemId) const {
    int total = 0;
    for (const auto& s : slots_)
        if (!s.empty() && s.itemId == itemId) total += s.count;
    return total;
}

// --- Recipe matching ---------------------------------------------------------

namespace {

bool stacks_match(const ItemStack& have, const Ingredient& want) {
    if (want.itemId == 0) return have.empty();
    return !have.empty() && have.itemId == want.itemId;
}

} // namespace

const Recipe* RecipeBook::match(const std::vector<ItemStack>& grid, int gridW) const {
    int gridH = (int)grid.size() / gridW;
    for (const auto& r : recipes_) {
        if (r.isShaped()) {
            int pH = (int)r.pattern.size();
            int pW = (int)r.pattern[0].size();
            if (pH > gridH || pW > gridW) continue;
            // Slide the pattern across every anchor position.
            for (int oy = 0; oy + pH <= gridH; ++oy) {
                for (int ox = 0; ox + pW <= gridW; ++ox) {
                    bool ok = true;
                    for (int gy = 0; gy < gridH && ok; ++gy) {
                        for (int gx = 0; gx < gridW && ok; ++gx) {
                            const ItemStack& cell = grid[gy * gridW + gx];
                            if (gy >= oy && gy < oy + pH && gx >= ox && gx < ox + pW) {
                                char ch = r.pattern[gy - oy][gx - ox];
                                if (ch == ' ') {
                                    if (!cell.empty()) ok = false;
                                } else {
                                    auto it = r.key.find(ch);
                                    const Ingredient* want = it != r.key.end() ? &it->second : nullptr;
                                    if (!want || !stacks_match(cell, *want) ||
                                        cell.count < want->count)
                                        ok = false;
                                }
                            } else if (!cell.empty()) {
                                ok = false; // must be fully outside pattern area
                            }
                        }
                    }
                    if (ok) return &r;
                }
            }
        } else {
            // Shapeless: multiset containment of ingredients in the grid cells.
            std::vector<bool> used(grid.size(), false);
            bool ok = true;
            for (const auto& ing : r.shapeless) {
                bool found = false;
                for (size_t i = 0; i < grid.size(); ++i) {
                    if (used[i] || grid[i].empty()) continue;
                    if (grid[i].itemId == ing.itemId && grid[i].count >= ing.count) {
                        used[i] = true;
                        found = true;
                        break;
                    }
                }
                if (!found) { ok = false; break; }
            }
            if (!ok) continue;
            // Extra items in the grid invalidate the craft.
            for (size_t i = 0; i < grid.size(); ++i)
                if (!used[i] && !grid[i].empty()) { ok = false; break; }
            if (ok) return &r;
        }
    }
    return nullptr;
}

void RecipeBook::loadDefaults(uint32_t (*idOf)(const char*)) {
    auto item = [idOf](const char* n) { return idOf(n); };
    auto stack = [](uint32_t id, int count) {
        ItemStack s; s.itemId = id; s.count = count; return s;
    };

    // Oak log -> 4 oak planks (shapeless).
    {
        Recipe r;
        r.name = "oak_planks";
        r.shapeless = {{item("minecraft:oak_log"), 1}};
        r.result = stack(item("minecraft:oak_planks"), 4);
        add(std::move(r));
    }
    // 2 planks vertical -> 4 sticks.
    {
        Recipe r;
        r.name = "sticks";
        r.pattern = {"P", "P"};
        r.key['P'] = {item("minecraft:oak_planks"), 1};
        r.result = stack(item("minecraft:stick"), 4);
        add(std::move(r));
    }
    // 4 planks (2x2) -> crafting table.
    {
        Recipe r;
        r.name = "crafting_table";
        r.pattern = {"PP", "PP"};
        r.key['P'] = {item("minecraft:oak_planks"), 1};
        r.result = stack(item("minecraft:crafting_table"), 1);
        add(std::move(r));
    }
    // 8 cobblestone ring -> furnace.
    {
        Recipe r;
        r.name = "furnace";
        r.pattern = {"CCC", "C C", "CCC"};
        r.key['C'] = {item("minecraft:cobblestone"), 1};
        r.result = stack(item("minecraft:furnace"), 1);
        add(std::move(r));
    }
    // Plank + 2 sticks -> wooden pickaxe (shaped).
    {
        Recipe r;
        r.name = "wooden_pickaxe";
        r.pattern = {"PPP", " S ", " S "};
        r.key['P'] = {item("minecraft:oak_planks"), 1};
        r.key['S'] = {item("minecraft:stick"), 1};
        r.result = stack(item("minecraft:wooden_pickaxe"), 1);
        r.result.durability = 59;
        add(std::move(r));
    }
}

} // namespace obsidian::gameplay
