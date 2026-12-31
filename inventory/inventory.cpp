#include "inventory/inventory.h"

#include <algorithm>

namespace obsidian {

Inventory::Inventory() {
    // A small survival starter inventory makes the first world immediately playable.
    slots_[0] = {2, 32};
    slots_[1] = {9, 32};
    slots_[2] = {4, 16};
    slots_[3] = {10, 8};
    slots_[4] = {1000, 1}; // wooden pickaxe (item-only registry ID)
}

ItemStack& Inventory::slot(std::size_t index) { return slots_.at(index); }
const ItemStack& Inventory::slot(std::size_t index) const { return slots_.at(index); }
void Inventory::select_slot(int slot) { if (slot >= 0 && slot < 9) selected_ = slot; }

bool Inventory::add_item(std::uint32_t item_id, int count) {
    if (item_id == 0 || count <= 0) return false;
    for (auto& stack : slots_) {
        if (stack.item_id == item_id && stack.count < 64) {
            const auto amount = std::min(count, 64 - stack.count);
            stack.count += amount;
            count -= amount;
            if (count == 0) return true;
        }
    }
    for (auto& stack : slots_) {
        if (stack.empty()) {
            stack = {item_id, std::min(count, 64)};
            count -= stack.count;
            if (count == 0) return true;
        }
    }
    return count == 0;
}

bool Inventory::remove_item(std::uint32_t item_id, int count) {
    if (count <= 0 || this->count(item_id) < count) return false;
    for (auto& stack : slots_) {
        if (stack.item_id != item_id) continue;
        const auto amount = std::min(count, stack.count);
        stack.count -= amount;
        count -= amount;
        if (stack.count == 0) stack = {};
        if (count == 0) return true;
    }
    return false;
}

bool Inventory::move_slot(std::size_t from, std::size_t to) {
    if (from >= slots_.size() || to >= slots_.size() || from == to) return false;
    std::swap(slots_[from], slots_[to]);
    return true;
}

void Inventory::clear() { slots_.fill({}); selected_ = 0; }
int Inventory::count(std::uint32_t item_id) const {
    int result = 0;
    for (const auto& stack : slots_) if (stack.item_id == item_id) result += stack.count;
    return result;
}

const std::vector<CraftRecipe>& Crafting::recipes() {
    static const std::vector<CraftRecipe> value{
        {{{7, 1}}, {9, 4}, "Oak Planks"},
        {{{9, 1}}, {1001, 4}, "Sticks"},
        {{{4, 1}}, {4, 1}, "Cobblestone"},
        {{{9, 4}}, {15, 1}, "Crafting Table"},
        {{{9, 8}}, {16, 1}, "Chest"}
    };
    return value;
}

bool Crafting::craft(const Inventory& inventory, Inventory& output, std::size_t recipe_index) const {
    if (recipe_index >= recipes().size()) return false;
    const auto& recipe = recipes()[recipe_index];
    for (const auto& ingredient : recipe.ingredients) {
        if (inventory.count(ingredient.item_id) < ingredient.count) return false;
    }
    Inventory copy = inventory;
    for (const auto& ingredient : recipe.ingredients) copy.remove_item(ingredient.item_id, ingredient.count);
    if (!copy.add_item(recipe.result.item_id, recipe.result.count)) return false;
    output = std::move(copy);
    return true;
}

} // namespace obsidian
