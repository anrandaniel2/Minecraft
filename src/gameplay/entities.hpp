#pragma once
// Remote entity storage: spawn/move/metadata/equipment plus render
// interpolation. Network position is the entity origin (feet for most
// types); the render position eases from the previous network position
// with the frame alpha. Animation is data-only here (state + clock);
// skeletal model evaluation lives in the model layer.
#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "../engine/core/math.hpp"
#include "items.hpp"

namespace obsidian {

struct MetadataValue {
    enum class Kind : uint8_t { Int, Long, Float, String, Bool, OptionalComponent };
    Kind kind = Kind::Int;
    int64_t integer = 0;
    double floating = 0.0;
    bool boolean = false;
    std::string str;
    static MetadataValue of_int(int64_t v) { MetadataValue m; m.kind = Kind::Int; m.integer = v; return m; }
    static MetadataValue of_float(double v) { MetadataValue m; m.kind = Kind::Float; m.floating = v; return m; }
    static MetadataValue of_string(std::string v) { MetadataValue m; m.kind = Kind::String; m.str = std::move(v); return m; }
    static MetadataValue of_bool(bool v) { MetadataValue m; m.kind = Kind::Bool; m.boolean = v; return m; }
};

struct Entity {
    uint64_t id = 0;
    std::string type_id; // "minecraft:zombie"
    Vec3 position{};     // feet centre (network)
    Vec3 previous_position{};
    Vec3 velocity{};
    float yaw_degrees = 0.0f, pitch_degrees = 0.0f;
    float previous_yaw_degrees = 0.0f, previous_pitch_degrees = 0.0f;
    bool on_ground = false;
    std::map<int32_t, MetadataValue> metadata;
    std::vector<ItemStack> equipment; // mainhand, offhand, armour...
    std::optional<std::string> custom_name;
    std::string animation_state = "idle";
    float animation_time = 0.0f;
    float walk_phase = 0.0f;

    // Interpolated render position at frame alpha in [0,1].
    Vec3 render_position(float alpha) const {
        return previous_position + (position - previous_position) * static_cast<double>(alpha);
    }
    float render_yaw(float alpha) const {
        float delta = yaw_degrees - previous_yaw_degrees;
        while (delta < -180.0f) delta += 360.0f;
        while (delta > 180.0f) delta -= 360.0f;
        return previous_yaw_degrees + delta * alpha;
    }
};

inline std::pair<double, double> entity_dimensions(const std::string& type_id) {
    // (width, height) builtin table; servers override via metadata.
    if (type_id == "minecraft:player") return {0.6, 1.8};
    if (type_id == "minecraft:pig") return {0.9, 0.9};
    if (type_id == "minecraft:sheep") return {0.9, 1.3};
    if (type_id == "minecraft:cow") return {0.9, 1.4};
    if (type_id == "minecraft:zombie" || type_id == "minecraft:husk") return {0.6, 1.95};
    if (type_id == "minecraft:skeleton") return {0.6, 1.99};
    if (type_id == "minecraft:creeper") return {0.6, 1.7};
    if (type_id == "minecraft:spider") return {1.4, 0.9};
    if (type_id == "minecraft:item") return {0.25, 0.25};
    if (type_id == "minecraft:arrow") return {0.25, 0.25};
    if (type_id == "minecraft:tnt") return {0.98, 0.98};
    if (type_id == "minecraft:boat") return {1.375, 0.5625};
    return {0.6, 1.8};
}

class EntityStore {
public:
    Entity& spawn(uint64_t id, const std::string& type_id, const Vec3& position, float yaw = 0.0f,
                  float pitch = 0.0f, bool on_ground = false) {
        Entity e;
        e.id = id;
        e.type_id = type_id;
        e.position = position;
        e.previous_position = position;
        e.yaw_degrees = yaw;
        e.pitch_degrees = pitch;
        e.previous_yaw_degrees = yaw;
        e.previous_pitch_degrees = pitch;
        e.on_ground = on_ground;
        auto [it, inserted] = entities_.emplace(id, std::move(e));
        (void)inserted;
        return it->second;
    }
    Entity* find(uint64_t id) {
        auto it = entities_.find(id);
        return it == entities_.end() ? nullptr : &it->second;
    }
    const Entity* find(uint64_t id) const {
        auto it = entities_.find(id);
        return it == entities_.end() ? nullptr : &it->second;
    }
    bool remove(uint64_t id) { return entities_.erase(id) > 0; }
    void clear() { entities_.clear(); }
    size_t size() const { return entities_.size(); }
    const std::unordered_map<uint64_t, Entity>& all() const { return entities_; }

    bool apply_move(uint64_t id, const Vec3& position, float yaw, float pitch, bool on_ground) {
        Entity* e = find(id);
        if (!e) return false;
        e->previous_position = e->position;
        e->previous_yaw_degrees = e->yaw_degrees;
        e->previous_pitch_degrees = e->pitch_degrees;
        e->position = position;
        e->yaw_degrees = yaw;
        e->pitch_degrees = pitch;
        e->on_ground = on_ground;
        return true;
    }
    void set_metadata(uint64_t id, int32_t key, MetadataValue value) {
        if (Entity* e = find(id)) e->metadata[key] = std::move(value);
    }
    void set_equipment(uint64_t id, std::vector<ItemStack> equipment) {
        if (Entity* e = find(id)) e->equipment = std::move(equipment);
    }
    // Entities within `radius` of `center` (render positions), nearest first.
    std::vector<const Entity*> query_radius(const Vec3& center, double radius,
                                            float alpha = 1.0f) const {
        std::vector<std::pair<double, const Entity*>> scored;
        for (const auto& [id, e] : entities_) {
            (void)id;
            Vec3 p = e.render_position(alpha);
            double d = (p - center).length();
            if (d <= radius) scored.emplace_back(d, &e);
        }
        std::sort(scored.begin(), scored.end(),
                  [](const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<const Entity*> out;
        out.reserve(scored.size());
        for (auto& [d, e] : scored) { (void)d; out.push_back(e); }
        return out;
    }
    // Advances animation clocks and walk phases by simulation dt (seconds).
    void tick_animations(double dt_seconds) {
        for (auto& [id, e] : entities_) {
            (void)id;
            e.animation_time += static_cast<float>(dt_seconds);
            double speed = (e.position - e.previous_position).horizontal_length();
            e.walk_phase += static_cast<float>(speed * 2.2);
            if (speed > 0.001) e.animation_state = "walk";
            else if (e.animation_state == "walk") e.animation_state = "idle";
        }
    }

private:
    std::unordered_map<uint64_t, Entity> entities_;
};

} // namespace obsidian
