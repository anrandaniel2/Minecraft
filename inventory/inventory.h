#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace obsidian {

struct ItemStack {
    std::uint32_t item_id = 0;
    int count = 0;
    bool empty() const { return item_id == 0 || count <= 0; }
};

struct CraftRecipe {
    std::vector<ItemStack> ingredients;
    ItemStack result;
    const char* name = "";
};

class Inventory {
public:
    static constexpr std::size_t kSlots = 36;
    Inventory();

    ItemStack& slot(std::size_t index);
    const ItemStack& slot(std::size_t index) const;
    int selected_slot() const { return selected_; }
    void select_slot(int slot);
    const ItemStack& held() const { return slot(static_cast<std::size_t>(selected_)); }
    bool add_item(std::uint32_t item_id, int count = 1);
    bool remove_item(std::uint32_t item_id, int count = 1);
    bool move_slot(std::size_t from, std::size_t to);
    void clear();
    int count(std::uint32_t item_id) const;
    const std::array<ItemStack, kSlots>& slots() const { return slots_; }

private:
    std::array<ItemStack, kSlots> slots_{};
    int selected_ = 0;
};

class Crafting {
public:
    static const std::vector<CraftRecipe>& recipes();
    bool craft(const Inventory& inventory, Inventory& output, std::size_t recipe_index) const;
};

} // namespace obsidian
