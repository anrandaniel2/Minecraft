#include "inventory.hpp"

#include <algorithm>

namespace obsidian {

ItemStack Inventory::add_stack(ItemStack stack) {
    if (stack.empty()) return {};
    uint8_t max_stack = items_.def(stack.item).max_stack;
    if (max_stack == 0) max_stack = 64;

    // Merge into partial stacks.
    for (auto& slot_ref : main_) {
        if (stack.empty()) break;
        if (!slot_ref.empty() && slot_ref.same_kind(stack) && slot_ref.count < max_stack) {
            uint8_t room = static_cast<uint8_t>(max_stack - slot_ref.count);
            uint8_t moved = std::min(room, stack.count);
            slot_ref.count = static_cast<uint8_t>(slot_ref.count + moved);
            stack.count = static_cast<uint8_t>(stack.count - moved);
        }
    }
    // Fill empty slots, hotbar first then the rest (main_ order already is).
    for (auto& slot_ref : main_) {
        if (stack.empty()) break;
        if (slot_ref.empty()) {
            uint8_t moved = std::min(max_stack, stack.count);
            slot_ref = stack;
            slot_ref.count = moved;
            stack.count = static_cast<uint8_t>(stack.count - moved);
        }
    }
    return stack;
}

uint32_t Inventory::remove_item(uint32_t item, uint32_t count) {
    uint32_t removed = 0;
    for (auto& slot_ref : main_) {
        if (removed >= count) break;
        if (!slot_ref.empty() && slot_ref.item == item) {
            uint32_t take = std::min<uint32_t>(slot_ref.count, count - removed);
            slot_ref.count = static_cast<uint8_t>(slot_ref.count - take);
            removed += take;
            if (slot_ref.count == 0) slot_ref = ItemStack{};
        }
    }
    return removed;
}

uint32_t Inventory::count_item(uint32_t item) const {
    uint32_t total = 0;
    for (const auto& s : main_)
        if (s.item == item) total += s.count;
    return total;
}

uint8_t Inventory::consume_at(size_t main_index, uint8_t amount) {
    if (main_index >= kMainSlots) return 0;
    ItemStack& s = main_[main_index];
    if (s.empty()) return 0;
    s.count = amount >= s.count ? 0 : static_cast<uint8_t>(s.count - amount);
    uint8_t left = s.count;
    if (left == 0) s = ItemStack{};
    return left;
}

} // namespace obsidian
