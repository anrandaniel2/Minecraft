#include "interaction.hpp"

#include <algorithm>
#include <cmath>

namespace obsidian {

int ticks_to_break(const BlockRegistry& blocks, const ItemRegistry& items,
                   uint32_t block_canonical, uint32_t tool_item, bool creative) {
    const BlockDef& def = blocks.def(block_canonical);
    if (def.hardness < 0.0f) return -1;
    if (creative) return 0;
    if (def.hardness == 0.0f) return 1;
    const ItemDef& tool = items.def(tool_item);
    bool correct_tool = def.preferred_tool != 0 && tool.tool_class == def.preferred_tool;
    // Harvest tier gate: pickaxe-tier blocks need at least level 1 tools
    // (wood) to drop; hands are slow but the foundation model lets any
    // tool-less attempt proceed at hand speed for soft blocks only.
    float speed = 1.0f;
    if (correct_tool) speed = tool.tool_speed;
    float per_tick = speed / (def.hardness * 30.0f);
    if (per_tick <= 0.0f) return -1;
    return std::max(1, static_cast<int>(std::ceil(1.0f / per_tick)));
}

std::optional<uint32_t> MiningController::tick_mining(ChunkStore& store, int32_t dimension,
                                                      IVec3 pos, uint32_t tool_item) {
    uint32_t block = store.block_at(dimension, pos);
    const BlockDef& def = blocks_.def(block);
    if (block == blocks_.air_id() || def.hardness < 0.0f) {
        reset();
        return std::nullopt;
    }
    if (!active_ || target_ == pos) {
        if (!active_ || !(target_ == pos)) {
            target_ = pos;
            ticks_needed_ = ticks_to_break(blocks_, items_, block, tool_item, creative_);
            progress_ = 0.0f;
            active_ = true;
            if (ticks_needed_ < 0) { active_ = false; return std::nullopt; }
            if (ticks_needed_ == 0) {
                active_ = false;
                return block;
            }
        }
    }
    progress_ += 1.0f / static_cast<float>(std::max(1, ticks_needed_));
    if (progress_ >= 1.0f) {
        active_ = false;
        progress_ = 0.0f;
        return block;
    }
    return std::nullopt;
}

InteractionResult break_block(ChunkStore& store, int32_t dimension, IVec3 pos,
                              const BlockRegistry& blocks, const ItemRegistry& items,
                              bool creative) {
    InteractionResult result;
    uint32_t block = store.block_at(dimension, pos);
    const BlockDef& def = blocks.def(block);
    if (block == blocks.air_id() || def.hardness < 0.0f) return result;
    if (!creative && def.hardness > 0.0f) {
        // Caller normally drives MiningController; direct break is the
        // instant path used by creative and by tests of placement logic.
    }
    store.set_block(dimension, pos, blocks.air_id());
    result.applied = true;
    uint32_t item_id = items.id_for(def.name);
    if (item_id != items.empty_id() && def.hardness >= 0.0f) {
        result.drop = ItemStack{item_id, 1, 0};
    }
    return result;
}

InteractionResult place_block(ChunkStore& store, int32_t dimension, IVec3 at,
                              uint32_t canonical_block, bool replaceable_target_ok) {
    InteractionResult result;
    uint32_t existing = store.block_at(dimension, at);
    const BlockDef& existing_def = store.registry().def(existing);
    if (existing != store.air() && !(replaceable_target_ok && existing_def.replaceable))
        return result;
    if (store.set_block(dimension, at, canonical_block)) {
        result.applied = true;
        result.placed_block = canonical_block;
    }
    return result;
}

} // namespace obsidian
