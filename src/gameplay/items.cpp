#include "items.hpp"

namespace obsidian {

ItemRegistry make_builtin_items(
    const std::vector<std::pair<uint32_t, std::string>>& block_items) {
    ItemRegistry reg;
    reg.register_def(ItemDef{"minecraft:air", 0, 0, 0, 1.0f, 0, false, 0});
    auto simple = [&](const char* name, uint8_t stack = 64) {
        reg.register_def(ItemDef{name, stack, 0, 0, 1.0f, 0, false, 0});
    };
    auto tool = [&](const char* name, uint8_t cls, uint8_t level, float speed, int dmg) {
        reg.register_def(ItemDef{name, 1, cls, level, speed, 0, false, dmg});
    };
    simple("minecraft:stick");
    simple("minecraft:coal");
    simple("minecraft:charcoal");
    simple("minecraft:iron_ingot");
    simple("minecraft:gold_ingot");
    simple("minecraft:diamond");
    simple("minecraft:flint");
    simple("minecraft:string");
    simple("minecraft:apple");
    simple("minecraft:bread");
    simple("minecraft:wheat");
    simple("minecraft:flint_and_steel", 1);
    // Wooden tier.
    tool("minecraft:wooden_pickaxe", 1, 1, 2.0f, 59);
    tool("minecraft:wooden_axe", 2, 1, 2.0f, 59);
    tool("minecraft:wooden_shovel", 3, 1, 2.0f, 59);
    tool("minecraft:wooden_sword", 4, 1, 2.0f, 59);
    // Stone tier.
    tool("minecraft:stone_pickaxe", 1, 2, 4.0f, 131);
    tool("minecraft:stone_axe", 2, 2, 4.0f, 131);
    tool("minecraft:stone_shovel", 3, 2, 4.0f, 131);
    tool("minecraft:stone_sword", 4, 2, 4.0f, 131);
    // Iron tier.
    tool("minecraft:iron_pickaxe", 1, 3, 6.0f, 250);
    tool("minecraft:iron_axe", 2, 3, 6.0f, 250);
    tool("minecraft:iron_shovel", 3, 3, 6.0f, 250);
    tool("minecraft:iron_sword", 4, 3, 6.0f, 250);
    // Diamond tier.
    tool("minecraft:diamond_pickaxe", 1, 4, 8.0f, 1561);
    tool("minecraft:diamond_axe", 2, 4, 8.0f, 1561);
    tool("minecraft:diamond_shovel", 3, 4, 8.0f, 1561);
    tool("minecraft:diamond_sword", 4, 4, 8.0f, 1561);

    for (const auto& [block_id, name] : block_items) {
        std::string item_name = name;
        // Block item name usually equals the block name in Bedrock.
        reg.register_def(ItemDef{item_name, 64, 0, 0, 1.0f, block_id, true, 0});
    }
    return reg;
}

} // namespace obsidian
