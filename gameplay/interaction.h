#pragma once

#include "entities/entity.h"
#include "gameplay/player.h"
#include "inventory/inventory.h"
#include "world/world.h"

#include <optional>

namespace obsidian {

struct RayHit {
    bool hit = false;
    BlockPos block;
    BlockPos face;
    float distance = 0.0f;
};

RayHit raycast_blocks(const World& world, const Vec3& origin, const Vec3& direction,
                      float max_distance = 6.0f);

class InteractionSystem {
public:
    RayHit targeted_block(const World& world, const Player& player, float reach = 6.0f) const;
    bool mine(World& world, Inventory& inventory, const Player& player,
              const RayHit& target, float delta_seconds);
    bool place(World& world, Inventory& inventory, const Player& player, const RayHit& target);
    bool attack(EntityManager& entities, const Player& player, float reach = 3.0f);
    float mining_progress() const { return mining_progress_; }
    void update(float delta_seconds) { attack_cooldown_ = std::max(0.0f, attack_cooldown_ - delta_seconds); }
    void cancel_mining() { mining_progress_ = 0.0f; mining_active_ = false; mining_key_ = {}; }

private:
    float mining_progress_ = 0.0f;
    BlockPos mining_key_{};
    bool mining_active_ = false;
    float attack_cooldown_ = 0.0f;
};

class ItemUseSystem {
public:
    bool use(Inventory& inventory, Player& player, int selected_slot);
    float cooldown() const { return cooldown_; }
    void update(float delta_seconds) { cooldown_ = std::max(0.0f, cooldown_ - delta_seconds); }
private:
    float cooldown_ = 0.0f;
};

} // namespace obsidian
