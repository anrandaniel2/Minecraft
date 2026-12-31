#include "gameplay/interaction.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace obsidian {
namespace {

Vec3 direction_from_player(const Player& player) {
    const auto cos_pitch = std::cos(player.pitch());
    return normalize(Vec3{std::sin(player.yaw()) * cos_pitch, std::sin(player.pitch()),
                          -std::cos(player.yaw()) * cos_pitch});
}

} // namespace

RayHit raycast_blocks(const World& world, const Vec3& origin, const Vec3& direction, float max_distance) {
    const auto dir = normalize(direction);
    if (length(dir) == 0.0f || max_distance <= 0.0f) return {};
    BlockPos current{static_cast<int>(std::floor(origin.x)), static_cast<int>(std::floor(origin.y)),
                     static_cast<int>(std::floor(origin.z))};
    const auto initial = world.get_block(current);
    if (is_solid(initial)) return {true, current, {0, 0, 0}, 0.0f};
    const auto step_x = dir.x > 0.0f ? 1 : dir.x < 0.0f ? -1 : 0;
    const auto step_y = dir.y > 0.0f ? 1 : dir.y < 0.0f ? -1 : 0;
    const auto step_z = dir.z > 0.0f ? 1 : dir.z < 0.0f ? -1 : 0;
    const auto delta_x = step_x == 0 ? std::numeric_limits<float>::infinity() : std::abs(1.0f / dir.x);
    const auto delta_y = step_y == 0 ? std::numeric_limits<float>::infinity() : std::abs(1.0f / dir.y);
    const auto delta_z = step_z == 0 ? std::numeric_limits<float>::infinity() : std::abs(1.0f / dir.z);
    const auto boundary_x = step_x > 0 ? current.x + 1.0f : current.x;
    const auto boundary_y = step_y > 0 ? current.y + 1.0f : current.y;
    const auto boundary_z = step_z > 0 ? current.z + 1.0f : current.z;
    auto max_x = step_x == 0 ? std::numeric_limits<float>::infinity() : (boundary_x - origin.x) / dir.x;
    auto max_y = step_y == 0 ? std::numeric_limits<float>::infinity() : (boundary_y - origin.y) / dir.y;
    auto max_z = step_z == 0 ? std::numeric_limits<float>::infinity() : (boundary_z - origin.z) / dir.z;
    BlockPos face{};
    float distance = 0.0f;
    for (int iterations = 0; iterations < 256 && distance <= max_distance; ++iterations) {
        int axis = 0;
        if (max_y < max_x && max_y < max_z) axis = 1;
        else if (max_z < max_x && max_z < max_y) axis = 2;
        if (axis == 0) {
            distance = max_x; current.x += step_x; max_x += delta_x; face = {-step_x, 0, 0};
        } else if (axis == 1) {
            distance = max_y; current.y += step_y; max_y += delta_y; face = {0, -step_y, 0};
        } else {
            distance = max_z; current.z += step_z; max_z += delta_z; face = {0, 0, -step_z};
        }
        if (distance > max_distance) break;
        if (is_solid(world.get_block(current))) return {true, current, face, distance};
    }
    return {};
}

RayHit InteractionSystem::targeted_block(const World& world, const Player& player, float reach) const {
    return raycast_blocks(world, player.eye_position(), direction_from_player(player), reach);
}

bool InteractionSystem::mine(World& world, Inventory& inventory, const Player& player,
                             const RayHit& target, float delta_seconds) {
    if (!target.hit || (target.face.x == 0 && target.face.y == 0 && target.face.z == 0)) return false;
    const auto id = world.get_block(target.block);
    const auto* definition = BlockRegistry::instance().get(id);
    if (!definition || definition->hardness >= 999.0f) return false;
    if (player.game_mode() == GameMode::Creative) {
        world.set_block(target.block, 0);
        inventory.add_item(id);
        cancel_mining();
        return true;
    }
    if (!mining_active_ || !(mining_key_ == target.block)) {
        mining_key_ = target.block;
        mining_active_ = true;
        mining_progress_ = 0.0f;
    }
    const float speed = inventory.held().item_id == 1000 ? 2.0f : 1.0f;
    mining_progress_ += delta_seconds * speed / std::max(0.05f, definition->hardness);
    if (mining_progress_ < 1.0f) return false;
    world.set_block(target.block, 0);
    inventory.add_item(id == 1 ? 4 : id);
    cancel_mining();
    return true;
}

bool InteractionSystem::place(World& world, Inventory& inventory, const Player& player,
                              const RayHit& target) {
    if (!target.hit || (target.face.x == 0 && target.face.y == 0 && target.face.z == 0)) return false;
    const auto item = inventory.held();
    const auto* definition = BlockRegistry::instance().get(item.item_id);
    if (!definition || definition->id == 0 || !definition->solid || item.count <= 0) return false;
    const BlockPos destination{target.block.x + target.face.x, target.block.y + target.face.y,
                               target.block.z + target.face.z};
    if (world.get_block(destination) != 0 && !is_liquid(world.get_block(destination))) return false;
    const PlayerBounds block_bounds{{static_cast<float>(destination.x), static_cast<float>(destination.y),
                                     static_cast<float>(destination.z)},
                                    {static_cast<float>(destination.x + 1), static_cast<float>(destination.y + 1),
                                     static_cast<float>(destination.z + 1)}};
    if (overlaps(player.bounds(), block_bounds)) return false;
    if (!world.set_block(destination, item.item_id)) return false;
    auto& held = inventory.slot(static_cast<std::size_t>(inventory.selected_slot()));
    if (--held.count <= 0) held = {};
    return true;
}

bool InteractionSystem::attack(EntityManager& entities, const Player& player, float reach) {
    if (attack_cooldown_ > 0.0f) return false;
    const auto origin = player.eye_position();
    const auto direction = direction_from_player(player);
    Entity* best = nullptr;
    float best_distance = reach;
    for (auto& entity : entities.entities()) {
        const auto to_entity = entity.position - origin;
        const auto distance = length(to_entity);
        if (distance > reach || distance < 0.001f) continue;
        if (dot(normalize(to_entity), direction) < 0.65f) continue;
        if (distance < best_distance) { best = &entity; best_distance = distance; }
    }
    if (!best) return false;
    best->health = std::max(0.0f, best->health - 4.0f);
    best->velocity += direction * 4.0f;
    attack_cooldown_ = 0.35f;
    if (best->health <= 0.0f) entities.remove(best->id);
    return true;
}

bool ItemUseSystem::use(Inventory& inventory, Player& player, int selected_slot) {
    if (cooldown_ > 0.0f) return false;
    auto& stack = inventory.slot(static_cast<std::size_t>(selected_slot));
    // Food item IDs are kept separate from block runtime IDs.
    if (stack.item_id != 1100 && stack.item_id != 1101) return false;
    player.heal(stack.item_id == 1100 ? 4.0f : 2.0f);
    if (--stack.count <= 0) stack = {};
    cooldown_ = 1.6f;
    return true;
}

} // namespace obsidian
