#include "test_framework.hpp"

#include "../src/assets/audio.hpp"
#include "../src/assets/png_info.hpp"
#include "../src/assets/resource_pack.hpp"
#include "../src/engine/core/arena.hpp"
#include "../src/engine/core/event.hpp"
#include "../src/engine/core/json.hpp"
#include "../src/engine/core/thread_pool.hpp"
#include "../src/engine/core/timing.hpp"
#include "../src/gameplay/inventory.hpp"
#include "../src/gameplay/items.hpp"
#include "../src/graphics/render_graph.hpp"
#include "../src/graphics/vertex.hpp"
#include "../src/networking/bridge_client.hpp"
#include "../src/networking/raknet.hpp"
#include "../src/networking/session.hpp"
#include "../src/platform/platform.hpp"
#include "../src/ui/hud.hpp"
#include "../src/ui/json_ui.hpp"

#include <filesystem>
#include <fstream>

using namespace obsidian;
namespace fs = std::filesystem;

namespace {

std::vector<uint8_t> make_stored_zip(const std::string& path, const std::string& content) {
    auto put16 = [](std::vector<uint8_t>& out, uint16_t v) {
        out.push_back(static_cast<uint8_t>(v & 0xFF));
        out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    };
    auto put32 = [&](std::vector<uint8_t>& out, uint32_t v) {
        for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>((v >> (8 * i)) & 0xFF));
    };
    std::vector<uint8_t> out;
    size_t local_offset = 0;
    put32(out, 0x04034b50u);
    put16(out, 20); put16(out, 0); put16(out, 0); put16(out, 0); put16(out, 0);
    put32(out, 0); // crc (reader ignores)
    put32(out, static_cast<uint32_t>(content.size()));
    put32(out, static_cast<uint32_t>(content.size()));
    put16(out, static_cast<uint16_t>(path.size())); put16(out, 0);
    out.insert(out.end(), path.begin(), path.end());
    out.insert(out.end(), content.begin(), content.end());
    size_t cd_offset = out.size();
    put32(out, 0x02014b50u);
    put16(out, 20); put16(out, 20); put16(out, 0); put16(out, 0); put16(out, 0); put16(out, 0);
    put32(out, 0);
    put32(out, static_cast<uint32_t>(content.size()));
    put32(out, static_cast<uint32_t>(content.size()));
    put16(out, static_cast<uint16_t>(path.size()));
    put16(out, 0); put16(out, 0); put16(out, 0); put16(out, 0);
    put32(out, 0);
    put32(out, static_cast<uint32_t>(local_offset));
    out.insert(out.end(), path.begin(), path.end());
    size_t cd_size = out.size() - cd_offset;
    put32(out, 0x06054b50u);
    put16(out, 0); put16(out, 0); put16(out, 1); put16(out, 1);
    put32(out, static_cast<uint32_t>(cd_size));
    put32(out, static_cast<uint32_t>(cd_offset));
    put16(out, 0);
    return out;
}

void write_text(const fs::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
}

} // namespace

void run_systems_tests() {
    // --- math ----------------------------------------------------------------------------------------
    {
        Vec3 look = view_direction(0.0f, 0.0f);
        CHECK_NEAR(look.z, 1.0, 1e-5);
        CHECK_NEAR(look.x, 0.0, 1e-5);
        Vec3 down = view_direction(90.0f, 0.0f);
        CHECK_NEAR(down.y, -1.0, 1e-4);
        CHECK_NEAR(wrap_degrees(190.0f), -170.0f, 1e-4);
        CHECK(floor_div(-1, 16) == -1);
        CHECK(positive_mod(-1, 16) == 15);
        CHECK(floor_div(17, 16) == 1);
        Aabb a{{0, 0, 0}, {1, 1, 1}};
        CHECK(!a.intersects({{1, 0, 0}, {2, 1, 1}})); // touching faces don't overlap
        CHECK(a.intersects({{0.5, 0, 0}, {2, 1, 1}}));
    }
    // --- JSON ------------------------------------------------------------------------------------------
    {
        auto value = parse_json(R"({"a":[1,2.5,true,"x"],"b":{"c":-3}})");
        CHECK(value.has_value());
        if (value) {
            CHECK(value->find("a")->as_array().size() == 4);
            CHECK(value->find("b")->find("c")->as_int() == -3);
            auto reparsed = parse_json(value->dump());
            CHECK(reparsed.has_value());
        }
        std::string error;
        CHECK(!parse_json("{not json", &error).has_value());
        CHECK(!error.empty());
        CHECK(!parse_json(R"({"a":})").has_value());
    }
    // --- thread pool / arena / fixed timestep --------------------------------------------------------------
    {
        ThreadPool pool(4, 1024);
        std::atomic<int> counter{0};
        pool.parallel_for(500, [&](size_t) { counter.fetch_add(1); });
        CHECK(counter.load() == 500);
        Arena arena(1024);
        void* p1 = arena.allocate(100, 16);
        void* p2 = arena.allocate(100, 16);
        CHECK(p1 != nullptr && p2 != nullptr && p1 != p2);
        CHECK(reinterpret_cast<uintptr_t>(p1) % 16 == 0);
        arena.reset();
        CHECK(arena.used_bytes() == 0);
    }
    {
        FixedTimestep fixed(0.05, 8);
        CHECK(fixed.advance(0.049) == 0);
        CHECK(fixed.advance(0.002) == 1);
        CHECK(fixed.total_ticks() == 1);
        CHECK(fixed.advance(10.0) == 8); // capped, backlog dropped
        CHECK(fixed.alpha() >= 0.0f && fixed.alpha() < 1.0f);
    }
    // --- event bus -------------------------------------------------------------------------------------------
    {
        EventBus bus;
        int seen = 0;
        bus.subscribe("test", [&](const Event& e) { seen += static_cast<int>(e.a); });
        Event e;
        e.type = "test";
        e.a = 5;
        bus.publish(e);
        bus.publish(e);
        CHECK(seen == 10);
    }
    // --- headless platform ------------------------------------------------------------------------------------
    {
        HeadlessPlatform platform;
        CHECK(platform.init(WindowConfig{"t", 800, 600}));
        platform.push_key(Key::W, true);
        platform.set_resize(1024, 768);
        auto events = platform.poll_events();
        CHECK(events.size() == 2);
        CHECK(platform.input().key_down(Key::W));
        CHECK(platform.width() == 1024);
        double forward = 0, strafe = 0;
        movement_axes(platform.input(), forward, strafe);
        CHECK(forward == 1.0);
        platform.input().clear_deltas();
    }
    // --- render graph -------------------------------------------------------------------------------------------
    {
        RenderGraph graph;
        graph.add_pass({"shadow", {}, {"shadow_map"}});
        graph.add_pass({"terrain", {"shadow_map"}, {"frame"}});
        graph.add_pass({"present", {"frame"}, {}});
        auto order = graph.schedule({});
        CHECK(order.size() == 3);
        if (order.size() == 3) {
            CHECK(graph.passes()[order[0]].name == "shadow");
            CHECK(graph.passes()[order[2]].name == "present");
        }
        RenderGraph cyclic;
        cyclic.add_pass({"a", {"r2"}, {"r1"}});
        cyclic.add_pass({"b", {"r1"}, {"r2"}});
        std::string error;
        CHECK(cyclic.schedule({}, &error).empty());
        CHECK(!error.empty());
        RenderGraph missing;
        missing.add_pass({"x", {"nope"}, {"y"}});
        CHECK(missing.schedule({}).empty());
        CHECK(missing.schedule({"nope"}).size() == 1);
    }
    // --- bytes / varint --------------------------------------------------------------------------------------------
    {
        ByteWriter writer;
        writer.var_i32(-12345);
        writer.var_i32(0);
        writer.var_i32(987654);
        ByteReader reader(writer.data());
        CHECK(reader.var_i32() == -12345);
        CHECK(reader.var_i32() == 0);
        CHECK(reader.var_i32() == 987654);
        CHECK(reader.ok());
        ByteReader truncated(writer.data());
        truncated.skip(100);
        CHECK(!truncated.ok() || truncated.at_end());
    }
    // --- RakNet structs ----------------------------------------------------------------------------------------------
    {
        auto ping = encode_offline_ping(123456789, 4242);
        CHECK(ping.size() == 1 + 8 + 16 + 8);
        CHECK(ping[0] == raknet_id::kUnconnectedPing);
        CHECK(raknet_magic_matches(ping.data(), 9, ping.size()));

        // Build a pong: id, ts BE, magic, server guid BE, len BE, name.
        ByteWriter pong;
        pong.u8(raknet_id::kUnconnectedPong);
        pong.i64be(111);
        pong.bytes(kRakNetMagic.data(), kRakNetMagic.size());
        pong.i64be(777);
        pong.u8(0); pong.u8(4);
        pong.bytes(std::vector<uint8_t>{'M', 'C', 'P', 'E'});
        auto decoded = decode_offline_pong(pong.data().data(), pong.data().size());
        CHECK(decoded.has_value());
        if (decoded) {
            CHECK(decoded->server_guid == 777);
            CHECK(decoded->server_name == "MCPE");
        }

        auto request1 = encode_open_connection_request1(11, 1400);
        CHECK(request1.size() == 1400);
        CHECK(request1[0] == raknet_id::kOpenConnectionRequest1);
        CHECK(raknet_magic_matches(request1.data(), 1, request1.size()));

        RakNetAddress address;
        address.ipv4 = {127, 0, 0, 1};
        address.port = 19132;
        auto request2 = encode_open_connection_request2(address, 1400, 99);
        CHECK(request2[0] == raknet_id::kOpenConnectionRequest2);
        CHECK(request2[17] == 4);
        CHECK(request2[18] == static_cast<uint8_t>(~127) && request2[21] == static_cast<uint8_t>(~1)); // inverted per RakNet
        CHECK(request2[22] == static_cast<uint8_t>(19132 >> 8));
        CHECK(request2[23] == static_cast<uint8_t>(19132 & 0xFF));

        // Reply1 round trip
        ByteWriter reply1;
        reply1.u8(raknet_id::kOpenConnectionReply1);
        reply1.bytes(kRakNetMagic.data(), kRakNetMagic.size());
        reply1.i64be(555);
        reply1.u8(0);
        reply1.u8(0x05); reply1.u8(0x78); // mtu 1400
        auto decoded_reply = decode_open_connection_reply1(reply1.data().data(), reply1.data().size());
        CHECK(decoded_reply.has_value());
        if (decoded_reply) {
            CHECK(decoded_reply->server_guid == 555);
            CHECK(decoded_reply->mtu == 1400);
        }

        uint32_t sequence = 0;
        std::vector<uint8_t> frame;
        CHECK(encode_connected_frame_unreceipted_checked(
            reinterpret_cast<const uint8_t*>("hi"), 2, 1400, sequence, frame));
        CHECK(!frame.empty() && frame[0] == 0x80);
        std::vector<uint8_t> huge(2000, 1);
        CHECK(!encode_connected_frame_unreceipted_checked(huge.data(), huge.size(), 1400,
                                                          sequence, frame));
    }
    // --- bridge framing -----------------------------------------------------------------------------------------------
    {
        BridgeEvent event;
        event.kind = "text";
        event.payload = JsonValue::object();
        event.payload.set("message", JsonValue("hello bridge"));
        auto frame = encode_bridge_frame(event);
        std::vector<uint8_t> buffer;
        size_t dropped = 0;
        // Partial frame first: no event, no drop.
        buffer.insert(buffer.end(), frame.begin(), frame.begin() + 5);
        auto none = extract_bridge_frames(buffer, dropped);
        CHECK(none.empty());
        CHECK(dropped == 0);
        buffer.insert(buffer.end(), frame.begin() + 5, frame.end());
        auto events = extract_bridge_frames(buffer, dropped);
        CHECK(events.size() == 1);
        if (!events.empty()) {
            CHECK(events[0].kind == "text");
            CHECK(events[0].payload.find("message")->as_string() == "hello bridge");
        }
    }
    // --- session over loopback transport --------------------------------------------------------------------------------
    {
        BlockRegistry registry = make_builtin_registry();
        ChunkStore store(registry);
        LoopbackTransport transport;
        EventBus bus;
        BedrockSession session(transport, store, registry, &bus);
        bool corrected = false;
        bool chatted = false;
        session.set_callbacks({
            [&](const PlayerCorrection& c) {
                corrected = true;
                CHECK_NEAR(c.position.x, 1.0, 1e-9);
            },
            nullptr,
            [&](const std::string& m) { chatted = m == "hi there"; },
        });
        CHECK(session.connect_to("127.0.0.1", 19132, "Tester"));
        CHECK(session.state() == SessionState::RakNetConnecting);
        CHECK(!transport.sent().empty());
        CHECK(transport.sent()[0].kind == "connect");
        transport.clear_sent();

        auto inject = [&](const std::string& kind, JsonValue payload) {
            transport.inject(BridgeEvent{kind, std::move(payload)});
        };
        inject("raknet_connected", JsonValue::object());
        session.poll();
        CHECK(session.state() == SessionState::Authenticating);

        JsonValue status = JsonValue::object();
        status.set("status", JsonValue(static_cast<int64_t>(0)));
        inject("play_status", status);
        session.poll();
        CHECK(session.state() == SessionState::InResourcePacks);

        JsonValue start = JsonValue::object();
        start.set("entity_id", JsonValue(static_cast<int64_t>(42)));
        start.set("dimension", JsonValue(static_cast<int64_t>(0)));
        start.set("spawn_x", JsonValue(0.5));
        start.set("spawn_y", JsonValue(70.0));
        start.set("spawn_z", JsonValue(0.5));
        inject("start_game", start);
        session.poll();
        CHECK(session.playing());
        CHECK(session.local_entity_id() == 42);

        // Level chunk: one uniform stone section at sub-chunk y=4 (blocks 64..79).
        uint32_t stone = registry.canonical_id("minecraft:stone");
        SubChunk section = SubChunk::from_runtime_ids(
            [&] { std::array<uint32_t, kBlocksPerSubChunk> a{}; a.fill(stone); return a; }());
        auto wire = encode_subchunk_v8(section, [](uint32_t canonical) { return canonical; });
        JsonValue chunk = JsonValue::object();
        chunk.set("chunk_x", JsonValue(static_cast<int64_t>(0)));
        chunk.set("chunk_z", JsonValue(static_cast<int64_t>(0)));
        chunk.set("base_sub_chunk_y", JsonValue(static_cast<int64_t>(4)));
        chunk.set("data_hex", JsonValue(hex_encode(wire)));
        inject("level_chunk", chunk);
        session.poll();
        CHECK(store.block_at(0, 0, 64, 0) == stone);
        CHECK(store.block_at(0, 15, 79, 15) == stone);

        // Block update to dirt at (3,65,3).
        uint32_t dirt = registry.canonical_id("minecraft:dirt");
        JsonValue updates = JsonValue::object();
        JsonValue list = JsonValue::array();
        JsonValue one = JsonValue::object();
        one.set("x", JsonValue(static_cast<int64_t>(3)));
        one.set("y", JsonValue(static_cast<int64_t>(65)));
        one.set("z", JsonValue(static_cast<int64_t>(3)));
        one.set("layer", JsonValue(static_cast<int64_t>(0)));
        one.set("runtime_id", JsonValue(static_cast<int64_t>(dirt)));
        list.push(one);
        updates.set("updates", list);
        inject("block_updates", updates);
        session.poll();
        CHECK(store.block_at(0, 3, 65, 3) == dirt);

        JsonValue move = JsonValue::object();
        move.set("x", JsonValue(1.0));
        move.set("y", JsonValue(70.0));
        move.set("z", JsonValue(2.0));
        move.set("yaw", JsonValue(10.0));
        move.set("pitch", JsonValue(0.0));
        move.set("on_ground", JsonValue(true));
        move.set("tick", JsonValue(static_cast<int64_t>(9)));
        inject("move_player_correction", move);
        JsonValue chat = JsonValue::object();
        chat.set("message", JsonValue("hi there"));
        inject("text", chat);
        session.poll();
        CHECK(corrected);
        CHECK(chatted);

        CHECK(session.send_move({1, 2, 3}, 0, 0, true, 10));
        CHECK(!transport.sent().empty());
        CHECK(transport.sent().back().kind == "move_player");
        session.disconnect();
        CHECK(session.state() == SessionState::Disconnected);
    }
    // --- JSON-UI + layout ----------------------------------------------------------------------------------------------
    {
        const char* doc = R"({
          "namespace": "test",
          "main": {
            "type": "panel",
            "size": ["100%", "100%"],
            "controls": [
              { "title@test.title": { "type": "label", "text": "Hello", "$label": "x" } },
              { "ok_button": {
                  "type": "button", "text": "OK",
                  "anchor_from": "center", "anchor_to": "center",
                  "size": [200, 40], "offset": [0, 30]
              } }
            ]
          },
          "title": { "type": "label", "text": "Inherited", "size": [120, 20] }
        })";
        auto root = JsonUiLoader::load(doc);
        CHECK(root.has_value());
        if (root) {
            layout_tree(**root, {0, 0, 800, 600});
            Widget* button = (*root)->find_by_id("ok_button");
            CHECK(button != nullptr);
            if (button) {
                CHECK_NEAR(button->rect.x, 300.0, 0.5);
                CHECK_NEAR(button->rect.y, 310.0, 0.5); // center 300 + offset 30 - half height 20
                CHECK_NEAR(button->rect.w, 200.0, 0.5);
                CHECK_NEAR(button->rect.h, 40.0, 0.5);
            }
            Widget* title = (*root)->find_by_id("title@test.title");
            CHECK(title != nullptr);
            if (title) CHECK(title->type == WidgetType::Label);
            bool clicked = false;
            if (button) button->on_click = [&] { clicked = true; };
            Screen screen(std::move(*root));
            screen.layout({0, 0, 800, 600});
            CHECK(screen.handle_pointer(400, 340, true));
            CHECK(clicked);
        }
        std::string error;
        CHECK(!JsonUiLoader::load("{broken", {}, &error).has_value());
    }
    // --- HUD -------------------------------------------------------------------------------------------------------------
    {
        BlockRegistry registry = make_builtin_registry();
        auto items = make_builtin_items(registry.all_blocks());
        Inventory inventory(items);
        inventory.add_stack(ItemStack{items.id_for("minecraft:stone"), 5, 0});
        HudState state;
        state.health = 18;
        auto hud = build_hud(inventory, state);
        Widget* hotbar = hud->find_by_id("hotbar_0");
        CHECK(hotbar != nullptr);
        Widget* crosshair = hud->find_by_id("crosshair");
        CHECK(crosshair != nullptr);
        layout_tree(*hud, {0, 0, 1280, 720});
        Widget* hotbar_panel = hud->find_by_id("hotbar");
        CHECK(hotbar_panel != nullptr);
        if (hotbar_panel) CHECK(hotbar_panel->rect.w > 400.0f);
    }
    // --- audio --------------------------------------------------------------------------------------------------------------
    {
        NullAudioEngine engine;
        engine.set_listener({0, 0, 0}, 0);
        SoundEvent near_event;
        near_event.id = "dig.stone";
        near_event.position = {1, 0, 0};
        engine.play(near_event);
        SoundEvent far_event = near_event;
        far_event.position = {100, 0, 0};
        engine.play(far_event);
        CHECK(engine.played().size() == 2);
        if (engine.played().size() == 2) {
            CHECK(engine.played()[0].gain > engine.played()[1].gain);
            CHECK(engine.played()[0].gain > 0.9f);
        }
        // WAV parse: minimal PCM16 mono header.
        ByteWriter wav;
        auto put_tag = [&](const char* s) { for (int i = 0; i < 4; ++i) wav.u8(static_cast<uint8_t>(s[i])); };
        put_tag("RIFF"); wav.i32le(36 + 4); put_tag("WAVE");
        put_tag("fmt "); wav.i32le(16); wav.i16le(1); wav.i16le(1);
        wav.i32le(44100); wav.i32le(88200); wav.i16le(2); wav.i16le(16);
        put_tag("data"); wav.i32le(4); wav.i16le(100); wav.i16le(-100);
        auto parsed = parse_wav(wav.data().data(), wav.data().size());
        CHECK(parsed.has_value());
        if (parsed) {
            CHECK(parsed->sample_rate == 44100);
            CHECK(parsed->pcm.size() == 4);
        }
    }
    // --- PNG info + atlas ------------------------------------------------------------------------------------------------------
    {
        std::vector<uint8_t> png = {137, 80, 78, 71, 13, 10, 26, 10,
                                    0, 0, 0, 13, 'I', 'H', 'D', 'R',
                                    0, 0, 0, 16, 0, 0, 0, 32, 8, 6, 0, 0, 0};
        auto info = read_png_info(png.data(), png.size());
        CHECK(info.has_value());
        if (info) {
            CHECK(info->width == 16);
            CHECK(info->height == 32);
        }
        AtlasPacker atlas(256, 1);
        atlas.add_tile(TextureTile{"a", "a.png", 32, 32});
        atlas.add_tile(TextureTile{"b", "b.png", 64, 16});
        atlas.add_tile(TextureTile{"c", "c.png", 16, 16});
        CHECK(atlas.pack());
        const TileRect* ra = atlas.rect_for("a");
        const TileRect* rb = atlas.rect_for("b");
        const TileRect* rc = atlas.rect_for("c");
        CHECK(ra && rb && rc);
        if (ra && rb && rc) {
            auto overlaps = [](const TileRect& x, const TileRect& y) {
                return x.x < y.x + y.w && y.x < x.x + x.w && x.y < y.y + y.h && y.y < x.y + x.h;
            };
            CHECK(!overlaps(*ra, *rb));
            CHECK(!overlaps(*ra, *rc));
            CHECK(!overlaps(*rb, *rc));
            CHECK(ra->u0 >= 0.0f && ra->u1 <= 1.0f);
            CHECK(ra->v0 >= 0.0f && ra->v1 <= 1.0f);
        }
    }
    // --- ZIP stored entries -----------------------------------------------------------------------------------------------------
    {
        auto zip_bytes = make_stored_zip("manifest.json", "{\"hello\": 1}");
        ZipReader reader;
        CHECK(reader.open(zip_bytes));
        CHECK(reader.has_entry("manifest.json"));
        auto text = reader.read_text("manifest.json");
        CHECK(text.has_value());
        if (text) CHECK(*text == "{\"hello\": 1}");
        ZipReader bad;
        CHECK(!bad.open(std::vector<uint8_t>{1, 2, 3}));
    }
    // --- resource pack directory ----------------------------------------------------------------------------------------------
    {
        fs::path root = fs::temp_directory_path() / "obsidian_test_pack";
        std::error_code ec;
        fs::remove_all(root, ec);
        fs::create_directories(root / "blocks", ec);
        fs::create_directories(root / "textures" / "blocks", ec);
        write_text(root / "manifest.json", R"({
          "format_version": 2,
          "header": {"uuid": "11111111-2222-3333-4444-555555555555", "version": [1, 2, 3],
                     "min_engine_version": [1, 20, 0], "name": "Test Pack"},
          "dependencies": [{"uuid": "aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee", "version": [0, 1, 0]}]
        })");
        write_text(root / "blocks" / "blocks.json", R"({
          "minecraft:stone": {"textures": {"up": "mypack/stone_top", "down": "mypack/stone_bottom", "side": "mypack/stone_side"}, "sound": "stone"},
          "minecraft:dirt": {"textures": "mypack/dirt_all"}
        })");
        write_text(root / "textures" / "terrain_texture.json", R"({
          "texture_data": {
            "stone_top": {"textures": "textures/blocks/stone_top"},
            "dirt_all": {"textures": "textures/blocks/dirt_all"}
          }
        })");

        BlockRegistry registry = make_builtin_registry();
        AtlasPacker atlas;
        PackAssets assets;
        auto report = assets.load_directory(root, registry, atlas);
        CHECK(report.block_defs_parsed == 2);
        CHECK(report.tiles_registered == 2);
        uint32_t stone = registry.canonical_id("minecraft:stone");
        const BlockDef& stone_def = registry.def(stone);
        CHECK(registry.tile_name(stone_def.tiles[static_cast<size_t>(Face::PosY)]) == "stone_top");
        CHECK(registry.tile_name(stone_def.tiles[static_cast<size_t>(Face::NegY)]) == "stone_bottom");
        CHECK(registry.tile_name(stone_def.tiles[static_cast<size_t>(Face::PosX)]) == "stone_side");
        CHECK(stone_def.sound_group == "stone");

        // Discovery + parse round trip at the parent level.
        auto packs = discover_packs(fs::temp_directory_path());
        bool found = false;
        for (const auto& pack : packs) {
            if (pack.location == root && pack.manifest_ok) {
                found = true;
                CHECK(pack.manifest.uuid == "11111111-2222-3333-4444-555555555555");
                CHECK(pack.manifest.version[1] == 2);
                CHECK(pack.manifest.dependencies.size() == 1);
            }
        }
        // (discover scans the temp dir non-recursively; our pack is a subdir of it)
        CHECK(found);
        fs::remove_all(root, ec);
    }
    // --- pack manifest validation ----------------------------------------------------------------------------------------------
    {
        std::string error;
        auto missing = parse_json(R"({"format_version": 2})");
        CHECK(missing.has_value());
        if (missing) CHECK(!parse_pack_manifest(*missing, &error).has_value());
        CHECK(!error.empty());
    }
}
