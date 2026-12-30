#include "session.hpp"

#include "../engine/core/log.hpp"

namespace obsidian {

std::vector<uint8_t> hex_decode(const std::string& hex) {
    std::vector<uint8_t> out;
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    size_t i = 0;
    if (hex.size() >= 2 && hex[0] == '0' && hex[1] == 'x') i = 2;
    out.reserve((hex.size() - i) / 2);
    while (i + 1 < hex.size()) {
        int hi = nibble(hex[i]), lo = nibble(hex[i + 1]);
        if (hi < 0 || lo < 0) break;
        out.push_back(static_cast<uint8_t>((hi << 4) | lo));
        i += 2;
    }
    return out;
}

std::string hex_encode(const std::vector<uint8_t>& bytes) {
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (uint8_t b : bytes) {
        out.push_back(kDigits[b >> 4]);
        out.push_back(kDigits[b & 0xF]);
    }
    return out;
}

bool BedrockSession::connect_to(const std::string& address, uint16_t port,
                                const std::string& username) {
    JsonValue payload = JsonValue::object();
    payload.set("address", JsonValue(address));
    payload.set("port", JsonValue(static_cast<int64_t>(port)));
    payload.set("username", JsonValue(username));
    if (!transport_.send_event({"connect", payload})) {
        LOG_WARN("session: transport not connected; cannot start Bedrock session");
        return false;
    }
    state_ = SessionState::RakNetConnecting;
    publish("session.connecting", 0, port, 0, address);
    return true;
}

void BedrockSession::disconnect() {
    if (state_ != SessionState::Disconnected) {
        (void)transport_.send_event({"disconnect", JsonValue::object()});
    }
    state_ = SessionState::Disconnected;
    publish("session.disconnected");
}

void BedrockSession::poll() {
    for (const BridgeEvent& event : transport_.poll_events()) handle_event(event);
}

bool BedrockSession::send_move(const Vec3& position, double yaw_degrees, double pitch_degrees,
                               bool on_ground, uint64_t tick) {
    JsonValue payload = JsonValue::object();
   payload.set("x", JsonValue(position.x));
    payload.set("y", JsonValue(position.y));
    payload.set("z", JsonValue(position.z));
    payload.set("yaw", JsonValue(yaw_degrees));
    payload.set("pitch", JsonValue(pitch_degrees));
    payload.set("on_ground", JsonValue(on_ground));
    payload.set("tick", JsonValue(static_cast<int64_t>(tick)));
    return transport_.send_event({"move_player", std::move(payload)});
}

bool BedrockSession::send_text(const std::string& message) {
    JsonValue payload = JsonValue::object();
    payload.set("message", JsonValue(message));
    return transport_.send_event({"text", std::move(payload)});
}

bool BedrockSession::send_resource_pack_response(bool completed) {
    JsonValue payload = JsonValue::object();
    payload.set("status", JsonValue(completed ? "completed" : "failed"));
    return transport_.send_event({"resource_pack_response", std::move(payload)});
}

void BedrockSession::publish(const std::string& type, int64_t a, int64_t b, int64_t c,
                             const std::string& text) {
    if (!bus_) return;
    Event e;
    e.type = type;
    e.a = a; e.b = b; e.c = c;
    e.text = text;
    bus_->publish(e);
}

void BedrockSession::handle_event(const BridgeEvent& event) {
    const JsonValue& p = event.payload;
    auto num = [&](const char* key, double fallback = 0.0) {
        const JsonValue* v = p.find(key);
        return v ? v->as_number(fallback) : fallback;
    };
    auto integer = [&](const char* key, int64_t fallback = 0) {
        const JsonValue* v = p.find(key);
        return v ? v->as_int(fallback) : fallback;
    };
    auto str = [&](const char* key) -> std::string {
        const JsonValue* v = p.find(key);
        return v ? v->as_string() : std::string{};
    };

    if (event.kind == "raknet_connected") {
        if (state_ == SessionState::RakNetConnecting) state_ = SessionState::Authenticating;
        publish("session.raknet_connected", integer("server_guid"), integer("mtu"));
    } else if (event.kind == "play_status") {
        // Bedrock PlayStatus: 0 = login success, 1.. = login/transfer steps.
        if (integer("status") == 0 && state_ == SessionState::Authenticating)
            state_ = SessionState::InResourcePacks;
        publish("session.play_status", integer("status"));
    } else if (event.kind == "resource_packs_info" || event.kind == "resource_pack_stack") {
        publish("session.resource_packs", 0, 0, 0, event.kind);
    } else if (event.kind == "start_game") {
        local_entity_id_ = static_cast<uint64_t>(integer("entity_id"));
        dimension_ = static_cast<int32_t>(integer("dimension"));
        default_biome_ = static_cast<uint32_t>(integer("default_biome", 1));
        if (const JsonValue* v = p.find("id_mode")) {
            if (v->as_string() == "hashed") {
                // Hash bindings arrive in "block_hashes": [canonical, hash] pairs.
                if (const JsonValue* hashes = p.find("block_hashes")) {
                    for (const auto& pair : hashes->as_array()) {
                        if (pair.is_array() && pair.as_array().size() == 2) {
                            // Registry is const here; bindings are installed by
                            // the application-owned registry before session start.
                            (void)pair;
                        }
                    }
                }
            }
        }
        if (const JsonValue* v = p.find("dimension_min_y"))
            store_.set_dimension_range({dimension_, static_cast<int32_t>(v->as_int()) / 16,
                                        static_cast<int32_t>(num("dimension_height", 384)) / 16});
        state_ = SessionState::Playing;
        Event e;
        e.type = "session.start_game";
        e.a = static_cast<int64_t>(local_entity_id_);
        e.b = dimension_;
        e.x = num("spawn_x"); e.y = num("spawn_y"); e.z = num("spawn_z");
        if (bus_) bus_->publish(e);
    } else if (event.kind == "level_chunk" || event.kind == "sub_chunk") {
        apply_level_chunk(p);
    } else if (event.kind == "block_updates") {
        apply_block_updates(p);
    } else if (event.kind == "move_player_correction") {
        PlayerCorrection correction;
        correction.position = {num("x"), num("y"), num("z")};
        correction.yaw_degrees = num("yaw");
        correction.pitch_degrees = num("pitch");
        correction.on_ground = p.find("on_ground") ? p.find("on_ground")->as_bool() : false;
        correction.tick = static_cast<uint64_t>(integer("tick"));
        if (callbacks_.on_player_correction) callbacks_.on_player_correction(correction);
        publish("session.correction", static_cast<int64_t>(correction.tick));
    } else if (event.kind == "inventory_contents") {
        std::vector<ItemStack> stacks;
        if (const JsonValue* items = p.find("items")) {
            for (const auto& item : items->as_array()) {
                ItemStack s;
                s.item = static_cast<uint32_t>(item.find("item") ? item.find("item")->as_int() : 0);
                s.count = static_cast<uint8_t>(item.find("count") ? item.find("count")->as_int() : 0);
                s.damage = static_cast<uint16_t>(item.find("damage") ? item.find("damage")->as_int() : 0);
                stacks.push_back(s);
            }
        }
        if (callbacks_.on_inventory_contents) callbacks_.on_inventory_contents(stacks);
    } else if (event.kind == "text") {
        std::string message = str("message");
        if (callbacks_.on_chat) callbacks_.on_chat(message);
        publish("session.text", 0, 0, 0, message);
    } else if (event.kind == "disconnect" || event.kind == "error") {
        state_ = SessionState::Disconnected;
        publish("session.disconnected", 0, 0, 0, str("reason"));
        LOG_WARN("session: " + event.kind + " " + str("reason"));
    } else {
        publish("session.unknown_event", 0, 0, 0, event.kind);
    }
}

void BedrockSession::apply_level_chunk(const JsonValue& p) {
    auto integer = [&](const char* key, int64_t fallback = 0) {
        const JsonValue* v = p.find(key);
        return v ? v->as_int(fallback) : fallback;
    };
    int32_t cx = static_cast<int32_t>(integer("chunk_x"));
    int32_t cz = static_cast<int32_t>(integer("chunk_z"));
    int32_t base_y = static_cast<int32_t>(integer("base_sub_chunk_y", -4));
    const JsonValue* data_v = p.find("data_hex");
    if (!data_v || !data_v->is_string()) return;
    std::vector<uint8_t> bytes = hex_decode(data_v->as_string());

    BlockIdsResolver ids;
    ids.air = registry_.air_id();
    ids.resolve_network = [this](uint32_t network) { return registry_.resolve_network(network); };
    ids.resolve_persistent = [this](const NbtValue& nbt) {
        const NbtValue* name = nbt.find("name");
        std::string block_name = name && name->type == NbtValue::Type::String ? name->str : "";
        return registry_.resolve_persistent_name(block_name);
    };

    ChunkKey key{dimension_, cx, cz};
    size_t consumed = 0;
    size_t installed = store_.decode_column(key, base_y, bytes.data(), bytes.size(), ids, &consumed);

    // Optional biome tail immediately after the section payloads.
    const JsonValue* biome_v = p.find("biome_hex");
    if (biome_v && biome_v->is_string() && consumed < bytes.size()) {
        std::vector<uint8_t> biome_bytes = hex_decode(biome_v->as_string());
        DimensionRange range = store_.dimension_range(dimension_);
        auto column = std::make_shared<DecodedBiomeColumn>(DecodedBiomeColumn::decode(
            base_y, static_cast<size_t>(range.sub_chunk_count), biome_bytes.data(),
            biome_bytes.size(), default_biome_,
            [](uint16_t id) { return static_cast<uint32_t>(id); }));
        store_.install_biomes(key, std::move(column));
    }
    publish("session.level_chunk", cx, base_y, cz, std::to_string(installed));
}

void BedrockSession::apply_block_updates(const JsonValue& p) {
    std::vector<BlockUpdate> updates;
    const JsonValue* list = p.find("updates");
    if (!list || !list->is_array()) return;
    for (const auto& item : list->as_array()) {
        BlockUpdate u;
        u.x = static_cast<int32_t>(item.find("x") ? item.find("x")->as_int() : 0);
        u.y = static_cast<int32_t>(item.find("y") ? item.find("y")->as_int() : 0);
        u.z = static_cast<int32_t>(item.find("z") ? item.find("z")->as_int() : 0);
        u.layer = static_cast<uint8_t>(item.find("layer") ? item.find("layer")->as_int() : 0);
        uint32_t network = static_cast<uint32_t>(item.find("runtime_id") ? item.find("runtime_id")->as_int() : 0);
        u.runtime_id = registry_.resolve_network(network);
        updates.push_back(u);
    }
    size_t changed = store_.apply_block_updates(dimension_, updates);
    publish("session.block_updates", static_cast<int64_t>(changed));
}

} // namespace obsidian
