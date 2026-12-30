#pragma once
// Block mining progress and block place/break interactions against a
// ChunkStore. Survival mining uses hardness and tool speed:
// progress per tick = tool_speed_effective / (hardness * 30), with the
// preferred tool class granting its speed only when its harvest tier
// suffices; creative breaks instantly. Drops are returned to the caller
// (inventory/network layer owns delivery).
#include <cstdint>
#include <optional>
#include <vector>

#include "../engine/core/math.hpp"
#include "../world/chunk_store.hpp"
#include "inventory.hpp"

namespace obsidian {

// Ticks to break `block` with `tool_item` (0 = bare hand), or -1 when the
// block is unbreakable / cannot be harvested in survival.
int ticks_to_break(const class BlockRegistry& blocks, const ItemRegistry& items,
                   uint32_t block_canonical, uint32_t tool_item, bool creative);

// Continuous mining state for the block currently being dug.
class MiningController {
public:
    MiningController(const BlockRegistry& blocks, const ItemRegistry& items, bool creative)
        : blocks_(blocks), items_(items), creative_(creative) {}
    // Advances mining on `pos` by one tick. Returns the broken block's
    // canonical id when the block breaks this tick.
    std::optional<uint32_t> tick_mining(ChunkStore& store, int32_t dimension, IVec3 pos,
                                        uint32_t tool_item);
    float progress() const { return progress_; }
    IVec3 target() const { return target_; }
    bool active() const { return active_; }
    void reset() { active_ = false; progress_ = 0.0f; }

private:
    const BlockRegistry& blocks_;
    const ItemRegistry& items_;
    bool creative_;
    bool active_ = false;
    IVec3 target_{};
    float progress_ = 0.0f;
    int ticks_needed_ = 0;
};

// Local prediction helpers shared by the demo/singleplayer path. In
// multiplayer the server is authoritative; these apply the same ops the
// session later confirms or corrects.
struct InteractionResult {
    bool applied = false;
    uint32_t placed_block = 0;
    ItemStack drop; // set on break when the block yields an item
};

InteractionResult break_block(ChunkStore& store, int32_t dimension, IVec3 pos,
                              const BlockRegistry& blocks, const ItemRegistry& items,
                              bool creative);
InteractionResult place_block(ChunkStore& store, int32_t dimension, IVec3 at,
                              uint32_t canonical_block, bool replaceable_target_ok = true);

} // namespace obsidian
