#include "block_def.hpp"
#include "../graphics/vertex.hpp"

namespace obsidian {
namespace {

BlockDef base(const char* name, uint32_t colour_rgb, const char* sound = "stone") {
    BlockDef d;
    d.name = name;
    d.sound_group = sound;
    d.default_colour =
        pack_abgr(static_cast<uint8_t>((colour_rgb >> 16) & 0xFF),
                  static_cast<uint8_t>((colour_rgb >> 8) & 0xFF),
                  static_cast<uint8_t>(colour_rgb & 0xFF));
    return d;
}
void tiles_all(BlockRegistry& reg, BlockDef& d, const char* tile) {
    uint32_t t = reg.tile_id_for_name(tile);
    d.tiles.fill(t);
}
void tiles_side_top_bottom(BlockRegistry& reg, BlockDef& d, const char* side, const char* top,
                            const char* bottom) {
    uint32_t s = reg.tile_id_for_name(side);
    d.tiles[static_cast<size_t>(Face::NegX)] = s;
    d.tiles[static_cast<size_t>(Face::PosX)] = s;
    d.tiles[static_cast<size_t>(Face::NegZ)] = s;
    d.tiles[static_cast<size_t>(Face::PosZ)] = s;
    d.tiles[static_cast<size_t>(Face::PosY)] = reg.tile_id_for_name(top);
    d.tiles[static_cast<size_t>(Face::NegY)] = reg.tile_id_for_name(bottom);
}
void solid_cube(BlockDef& d, bool opaque = true) {
    d.solid = true;
    d.opaque = opaque;
}
Aabb box(double x0, double y0, double z0, double x1, double y1, double z1) {
    return {{x0, y0, z0}, {x1, y1, z1}};
}

} // namespace

BlockRegistry make_builtin_registry() {
    BlockRegistry reg;
    // 0: air (must stay first).
    {
        BlockDef d = base("minecraft:air", 0x000000);
        d.selectable = false;
        d.replaceable = true;
        d.light_opacity = 0;
        tiles_all(reg, d, "air");
        reg.register_def(d);
    }
    auto add = [&](BlockDef d) { return reg.register_def(std::move(d)); };

    { BlockDef d = base("minecraft:stone", 0x7D7D7D); solid_cube(d); d.hardness = 1.5f; d.preferred_tool = 1; tiles_all(reg, d, "stone"); add(d); }
    { BlockDef d = base("minecraft:grass_block", 0x5FA33E, "grass");
      solid_cube(d); d.hardness = 0.6f; d.preferred_tool = 3;
      tiles_side_top_bottom(reg, d, "grass_block_side", "grass_block_top", "dirt"); d.tint = TintKind::Grass; add(d); }
    { BlockDef d = base("minecraft:dirt", 0x866043, "gravel"); solid_cube(d); d.hardness = 0.5f; d.preferred_tool = 3; tiles_all(reg, d, "dirt"); add(d); }
    { BlockDef d = base("minecraft:cobblestone", 0x7A7A7A); solid_cube(d); d.hardness = 1.5f; d.preferred_tool = 1; tiles_all(reg, d, "cobblestone"); add(d); }
    { BlockDef d = base("minecraft:bedrock", 0x565656); solid_cube(d); d.hardness = -1.0f; tiles_all(reg, d, "bedrock"); add(d); }
    { BlockDef d = base("minecraft:sand", 0xDBD3A0, "sand"); solid_cube(d); d.hardness = 0.5f; d.preferred_tool = 3; tiles_all(reg, d, "sand"); add(d); }
    { BlockDef d = base("minecraft:gravel", 0x847D74, "gravel"); solid_cube(d); d.hardness = 0.6f; d.preferred_tool = 3; tiles_all(reg, d, "gravel"); add(d); }
    { BlockDef d = base("minecraft:oak_planks", 0xA2824E, "wood"); solid_cube(d); d.hardness = 2.0f; d.preferred_tool = 2; tiles_all(reg, d, "oak_planks"); add(d); }
    { BlockDef d = base("minecraft:oak_log", 0x6B5334, "wood"); solid_cube(d); d.hardness = 2.0f; d.preferred_tool = 2;
      tiles_side_top_bottom(reg, d, "oak_log", "oak_log_top", "oak_log_top"); add(d); }
    { BlockDef d = base("minecraft:leaves", 0x3E7A26, "grass"); solid_cube(d, false); d.hardness = 0.2f; d.preferred_tool = 4; d.light_opacity = 2; d.tint = TintKind::Foliage; tiles_all(reg, d, "oak_leaves"); add(d); }
    { BlockDef d = base("minecraft:glass", 0xD6F2F5, "glass"); solid_cube(d, false); d.culls_same_type = true; d.hardness = 0.3f; d.light_opacity = 1; tiles_all(reg, d, "glass"); add(d); }
    { BlockDef d = base("minecraft:water", 0x2B4FD8, "liquid"); d.liquid = true; d.replaceable = true; d.selectable = false; d.light_opacity = 2; d.tint = TintKind::Water; tiles_all(reg, d, "water_still"); add(d); }
    { BlockDef d = base("minecraft:lava", 0xE05A14, "liquid"); d.liquid = true; d.selectable = false; d.light_emission = 15; d.tint = TintKind::None; tiles_all(reg, d, "lava_still"); add(d); }
    { BlockDef d = base("minecraft:snow_block", 0xF2FBFB, "snow"); solid_cube(d); d.hardness = 0.2f; d.preferred_tool = 3; tiles_all(reg, d, "snow"); add(d); }
    { BlockDef d = base("minecraft:ice", 0x9DB8E8, "glass"); solid_cube(d, false); d.culls_same_type = true; d.hardness = 0.5f; d.preferred_tool = 1; d.friction = 0.98f; tiles_all(reg, d, "ice"); add(d); }
    { BlockDef d = base("minecraft:stone_bricks", 0x7E7E7E); solid_cube(d); d.hardness = 1.5f; d.preferred_tool = 1; tiles_all(reg, d, "stonebrick"); add(d); }
    { BlockDef d = base("minecraft:bricks", 0x96635A); solid_cube(d); d.hardness = 2.0f; d.preferred_tool = 1; tiles_all(reg, d, "bricks"); add(d); }
    { BlockDef d = base("minecraft:tnt", 0xD65727); solid_cube(d); d.hardness = 0.0f; tiles_side_top_bottom(reg, d, "tnt_side", "tnt_top", "tnt_bottom"); add(d); }
    { BlockDef d = base("minecraft:bookshelf", 0xA2824E, "wood"); solid_cube(d); d.hardness = 1.5f; d.preferred_tool = 2; tiles_side_top_bottom(reg, d, "bookshelf", "oak_planks", "oak_planks"); add(d); }
    { BlockDef d = base("minecraft:clay", 0x9FA4B1); solid_cube(d); d.hardness = 2.0f; d.preferred_tool = 3; tiles_all(reg, d, "clay"); add(d); }
    { BlockDef d = base("minecraft:terracotta", 0xA75A3C); solid_cube(d); d.hardness = 1.25f; d.preferred_tool = 1; tiles_all(reg, d, "terracotta"); add(d); }
    { BlockDef d = base("minecraft:white_wool", 0xE8E8E8, "wool"); solid_cube(d); d.hardness = 0.8f; d.preferred_tool = 4; tiles_all(reg, d, "white_wool"); add(d); }
    { BlockDef d = base("minecraft:red_wool", 0xB02A22, "wool"); solid_cube(d); d.hardness = 0.8f; d.preferred_tool = 4; tiles_all(reg, d, "red_wool"); add(d); }
    { BlockDef d = base("minecraft:white_concrete", 0xD8D8D8); solid_cube(d); d.hardness = 1.8f; d.preferred_tool = 1; tiles_all(reg, d, "white_concrete"); add(d); }
    { BlockDef d = base("minecraft:glowstone", 0xC9A44A, "glass"); solid_cube(d); d.hardness = 0.3f; d.light_emission = 15; tiles_all(reg, d, "glowstone"); add(d); }
    { BlockDef d = base("minecraft:pumpkin", 0xC87E1B); solid_cube(d); d.hardness = 1.0f; d.preferred_tool = 2; tiles_side_top_bottom(reg, d, "pumpkin_side", "pumpkin_top", "pumpkin_side"); add(d); }
    { BlockDef d = base("minecraft:melon", 0x8A9A1E); solid_cube(d); d.hardness = 1.0f; d.preferred_tool = 2; tiles_all(reg, d, "melon"); add(d); }
    { BlockDef d = base("minecraft:soul_sand", 0x4A3226, "sand"); solid_cube(d); d.hardness = 0.5f; d.preferred_tool = 3; d.friction = 0.5f; tiles_all(reg, d, "soul_sand"); add(d); }
    { BlockDef d = base("minecraft:coal_ore", 0x6E6E6E); solid_cube(d); d.hardness = 3.0f; d.preferred_tool = 1; tiles_all(reg, d, "coal_ore"); add(d); }
    { BlockDef d = base("minecraft:iron_ore", 0x8A7A72); solid_cube(d); d.hardness = 3.0f; d.preferred_tool = 1; tiles_all(reg, d, "iron_ore"); add(d); }
    { BlockDef d = base("minecraft:diamond_ore", 0x6E7A78); solid_cube(d); d.hardness = 3.0f; d.preferred_tool = 1; tiles_all(reg, d, "diamond_ore"); add(d); }
    { BlockDef d = base("minecraft:gold_ore", 0x7A6E4E); solid_cube(d); d.hardness = 3.0f; d.preferred_tool = 1; tiles_all(reg, d, "gold_ore"); add(d); }
    // Partial shapes.
    { BlockDef d = base("minecraft:oak_slab", 0xA2824E, "wood"); d.solid = true; d.opaque = true; d.hardness = 2.0f; d.preferred_tool = 2;
      d.boxes = {box(0, 0, 0, 1, 0.5, 1)}; tiles_all(reg, d, "oak_planks"); add(d); }
    { BlockDef d = base("minecraft:stone_slab", 0x7D7D7D); d.solid = true; d.opaque = true; d.hardness = 1.5f; d.preferred_tool = 1;
      d.boxes = {box(0, 0, 0, 1, 0.5, 1)}; tiles_all(reg, d, "stone"); add(d); }
    { BlockDef d = base("minecraft:stone_stairs", 0x7D7D7D); d.solid = true; d.opaque = true; d.hardness = 1.5f; d.preferred_tool = 1;
      d.boxes = {box(0, 0, 0, 1, 0.5, 1), box(0, 0.5, 0, 1, 1, 0.5)}; tiles_all(reg, d, "stone"); add(d); }
    { BlockDef d = base("minecraft:oak_fence", 0xA2824E, "wood"); d.solid = true; d.opaque = true; d.hardness = 2.0f; d.preferred_tool = 2;
      d.boxes = {box(0.375, 0, 0.375, 0.625, 1, 0.625),
                 box(0, 0.5625, 0.375, 1, 0.6875, 0.625), box(0, 0.8125, 0.375, 1, 0.9375, 0.625),
                 box(0.375, 0.5625, 0, 0.625, 0.6875, 1), box(0.375, 0.8125, 0, 0.625, 0.9375, 1)};
      tiles_all(reg, d, "oak_planks"); add(d); }
    { BlockDef d = base("minecraft:torch", 0xE8B83A); d.solid = false; d.hardness = 0.0f; d.light_emission = 14; d.selectable = true;
      d.boxes = {box(0.4375, 0, 0.4375, 0.5625, 0.625, 0.5625)}; tiles_all(reg, d, "torch"); add(d); }
    { BlockDef d = base("minecraft:ladder", 0xA2824E, "wood"); d.solid = false; d.climbable = true; d.hardness = 0.4f; d.preferred_tool = 2;
      d.boxes = {box(0, 0, 0.4375, 1, 1, 0.5625)}; tiles_all(reg, d, "ladder"); add(d); }
    { BlockDef d = base("minecraft:cactus", 0x2E6B1E, "grass"); solid_cube(d); d.hardness = 0.4f;
      d.boxes = {box(0.0625, 0, 0.0625, 0.9375, 1, 0.9375)};
      tiles_side_top_bottom(reg, d, "cactus_side", "cactus_top", "cactus_bottom"); add(d); }
    { BlockDef d = base("minecraft:tall_grass", 0x7AB648, "grass"); d.is_cross = true; d.hardness = 0.0f; d.selectable = true; d.light_opacity = 1; d.tint = TintKind::Grass; tiles_all(reg, d, "tall_grass"); add(d); }
    { BlockDef d = base("minecraft:poppy", 0xC52A1B, "grass"); d.is_cross = true; d.hardness = 0.0f; d.selectable = true; d.light_opacity = 1; tiles_all(reg, d, "poppy"); add(d); }
    { BlockDef d = base("minecraft:snow_layer", 0xF2FBFB, "snow"); d.solid = true; d.opaque = true; d.hardness = 0.1f; d.preferred_tool = 3;
      d.boxes = {box(0, 0, 0, 1, 0.125, 1)}; tiles_all(reg, d, "snow"); add(d); }
    { BlockDef d = base("minecraft:crafting_table", 0x9A7B4F, "wood"); solid_cube(d); d.hardness = 2.5f; d.preferred_tool = 2; tiles_side_top_bottom(reg, d, "crafting_table_side", "crafting_table_top", "oak_planks"); add(d); }
    { BlockDef d = base("minecraft:furnace", 0x757575); solid_cube(d); d.hardness = 3.5f; d.preferred_tool = 1; tiles_side_top_bottom(reg, d, "furnace_front", "stone", "stonebrick"); add(d); }
    { BlockDef d = base("minecraft:chest", 0xA87B2E, "wood"); solid_cube(d); d.hardness = 2.5f; d.preferred_tool = 2; tiles_all(reg, d, "chest"); add(d); }
    return reg;
}

} // namespace obsidian
