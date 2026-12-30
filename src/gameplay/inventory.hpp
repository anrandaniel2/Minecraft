#pragma once
// Player inventory: 36 main slots (0..8 hotbar), 4 armour, 1 offhand.
// Stack merging honours each item's max stack size; add_stack returns
// the unplaced remainder.
#include <array>
#include <cstdint>
#include <optional>

#include "items.hpp"

namespace obsidian {

class Inventory {
public:
    static constexpr size_t kMainSlots = 36;
    static constexpr size_t kHotbarSlots = 9;
    static constexpr size_t kArmourSlots = 4;

    explicit Inventory(const ItemRegistry& items) : items_(items) {}

    const ItemRegistry& items() const { return items_; }
    ItemStack& slot(size_t index) { return main_[index]; }
    const ItemStack& slot(size_t index) const { return main_[index]; }
    ItemStack& armour(size_t index) { return armour_[index]; }
    const ItemStack& armour(size_t index) const { return armour_[index]; }
    ItemStack& offhand() { return offhand_; }
    const ItemStack& offhand() const { return offhand_; }

    size_t selected() const { return selected_; }
    void select(size_t hotbar_index) {
        if (hotbar_index < kHotbarSlots) selected_ = hotbar_index;
    }
    ItemStack& held() { return main_[selected_]; }
    const ItemStack& held() const { return main_[selected_]; }

    // Adds as much of `stack` as fits; returns the remainder (empty when
    // everything fit). Existing partial stacks merge first.
    ItemStack add_stack(ItemStack stack);
    // Removes up to `count` of item `item` across main slots; returns removed.
    uint32_t remove_item(uint32_t item, uint32_t count);
    uint32_t count_item(uint32_t item) const;
    // Consumes from a specific stack (e.g. held); returns remaining count.
    uint8_t consume_at(size_t main_index, uint8_t amount);
    bool consume_held(uint8_t amount = 1) {
        uint8_t before = held().count;
        uint8_t left = consume_at(selected_, amount);
        return left < before || amount == 0;
    }
    void swap_slots(size_t a, size_t b) {
        if (a < kMainSlots && b < kMainSlots) std::swap(main_[a], main_[b]);
    }

private:
    const ItemRegistry& items_;
    std::array<ItemStack, kMainSlots> main_{};
    std::array<ItemStack, kArmourSlots> armour_{};
    ItemStack offhand_{};
    size_t selected_ = 0;
};

} // namespace obsidian
