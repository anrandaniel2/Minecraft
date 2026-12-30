#include "test_framework.hpp"

#include "../src/world/biome.hpp"
#include "../src/world/chunk_store.hpp"
#include "../src/world/light_solver.hpp"
#include "../src/world/palette.hpp"
#include "../src/world/sub_chunk.hpp"

using namespace obsidian;

namespace {

BlockIdsResolver identity_resolver(uint32_t air = 0) {
    BlockIdsResolver ids;
    ids.air = air;
    ids.resolve_network = [](uint32_t id) { return id; };
    ids.resolve_persistent = [](const NbtValue&) { return 0; };
    return ids;
}

void append_u16be(std::vector<uint8_t>& out, uint16_t v) {
    out.push_back(static_cast<uint8_t>(v >> 8));
    out.push_back(static_cast<uint8_t>(v & 0xFF));
}
void append_i32be(std::vector<uint8_t>& out, int32_t v) {
    uint32_t u = static_cast<uint32_t>(v);
    for (int i = 3; i >= 0; --i) out.push_back(static_cast<uint8_t>((u >> (8 * i)) & 0xFF));
}
void append_nbt_string(std::vector<uint8_t>& out, const std::string& s) {
    append_u16be(out, static_cast<uint16_t>(s.size()));
    out.insert(out.end(), s.begin(), s.end());
}
// Builds a persistent palette entry compound:
// {name:"test:block", states:{facing:3, bits:LongArray[min,max]}}
std::vector<uint8_t> make_persistent_entry() {
    std::vector<uint8_t> out;
    out.push_back(10); // TAG_Compound root
    append_nbt_string(out, "");
    out.push_back(8); // TAG_String "name"
    append_nbt_string(out, "name");
    append_nbt_string(out, "test:block");
    out.push_back(10); // TAG_Compound "states"
    append_nbt_string(out, "states");
    out.push_back(3); // TAG_Int "facing" = -3
    append_nbt_string(out, "facing");
    append_i32be(out, -3);
    out.push_back(12); // TAG_LongArray "bits"
    append_nbt_string(out, "bits");
    append_i32be(out, 2);
    for (int64_t v : {INT64_MIN, INT64_MAX}) {
        uint64_t u = static_cast<uint64_t>(v);
        for (int i = 7; i >= 0; --i) out.push_back(static_cast<uint8_t>((u >> (8 * i)) & 0xFF));
    }
    out.push_back(0); // end states
    out.push_back(0); // end root
    return out;
}

} // namespace

void run_world_tests() {
    // --- palette layout constants (reference word counts) ----------------
    const size_t expected_words[9] = {0, 128, 256, 410, 512, 683, 820, 1024, 2048};
    const uint8_t bits_list[9] = {0, 1, 2, 3, 4, 5, 6, 8, 16};
    for (int i = 0; i < 9; ++i) CHECK(word_count_for_bits(bits_list[i]) == expected_words[i]);
    CHECK(linear_index(1, 3, 2) == ((1u << 8) | (2u << 4) | 3u));
    CHECK(bits_for_palette_len(1) == 0);
    CHECK(bits_for_palette_len(2) == 1);
    CHECK(bits_for_palette_len(5) == 3);
    CHECK(bits_for_palette_len(65) == 8); // 6 bits holds 64, so 65 needs 8 (7 unsupported)

    // --- from_runtime_ids storage order (XZY) ------------------------------
    {
        std::array<uint32_t, kBlocksPerSubChunk> values{};
        for (int x = 0; x < 16; ++x)
            for (int z = 0; z < 16; ++z)
                for (int y = 0; y < 16; ++y) {
                    uint32_t v = 1000u + static_cast<uint32_t>((x * 16 + z) * 16 + y);
                    values[((x * 16 + z) * 16) + y] = v;
                }
        SubChunk section = SubChunk::from_runtime_ids(values);
        CHECK(section.layer_count() == 1);
        for (int x = 0; x < 16; x += 5)
            for (int z = 0; z < 16; z += 3)
                for (int y = 0; y < 16; y += 7) {
                    auto got = section.runtime_id(0, static_cast<uint8_t>(x),
                                                  static_cast<uint8_t>(y),
                                                  static_cast<uint8_t>(z));
                    CHECK(got.has_value());
                    CHECK(*got == 1000u + static_cast<uint32_t>((x * 16 + z) * 16 + y));
                }
    }

    // --- set_at widening ---------------------------------------------------
    {
        PalettedStorage storage = PalettedStorage::uniform(7);
        CHECK(storage.set_at(linear_index(0, 0, 0), 9));
        CHECK(storage.runtime_id(0, 0, 0) == 9);
        CHECK(storage.runtime_id(1, 0, 0) == 7);
        CHECK(!storage.set_at(linear_index(0, 0, 0), 9));
        // Add many distinct values to force widening beyond 2 bits.
        for (uint32_t i = 0; i < 40; ++i) storage.set_at(i, 100 + i);
        CHECK(storage.runtime_id_at(39) == 139);
        CHECK(storage.bits_per_index() >= 6);
    }

    // --- v8 uniform decode --------------------------------------------------
    {
        std::vector<uint8_t> bytes = {8, 1, 0x01};
        append_var_i32(bytes, 5); // zigzag runtime id 5
        size_t consumed = 0;
        SubChunk section = SubChunk::decode_prefix(bytes.data(), bytes.size(),
                                                   identity_resolver(0), consumed);
        CHECK(consumed == bytes.size());
        CHECK(section.layer_count() == 1);
        CHECK(section.runtime_id(0, 3, 4, 5).value_or(999) == 5);
    }

    // --- v8 packed decode (hand-built 1-bit) --------------------------------
    {
        std::vector<uint8_t> bytes = {8, 1, 0x03}; // bits=1 runtime
        std::vector<uint32_t> words(word_count_for_bits(1), 0);
        words[0] = 2; // bit 1 set: linear 1 (x0,z0,y1) -> palette index 1
        for (uint32_t w : words) {
            bytes.push_back(static_cast<uint8_t>(w & 0xFF));
            bytes.push_back(static_cast<uint8_t>((w >> 8) & 0xFF));
            bytes.push_back(static_cast<uint8_t>((w >> 16) & 0xFF));
            bytes.push_back(static_cast<uint8_t>((w >> 24) & 0xFF));
        }
        append_var_i32(bytes, 2);
        append_var_i32(bytes, 7);
        append_var_i32(bytes, 9);
        bytes.push_back(0xAA);
        size_t consumed = 0;
        SubChunk section = SubChunk::decode_prefix(bytes.data(), bytes.size(),
                                                   identity_resolver(0), consumed);
        CHECK(section.runtime_id(0, 0, 0, 0).value_or(0) == 7);
        CHECK(section.runtime_id(0, 0, 1, 0).value_or(0) == 9);
        CHECK(consumed == bytes.size() - 1); // trailing byte untouched
    }

    // --- out-of-range palette indices zeroed (vanilla) ----------------------
    {
        // 1-bit storage, palette of 1, word cell says index 1 -> entry 0.
        PalettedStorage storage = PalettedStorage::from_packed(1, {0xFFFFFFFFu}, {42});
        CHECK(storage.palette_size() == 1);
        CHECK(storage.runtime_id_at(0) == 42);
        CHECK(storage.runtime_id_at(5) == 42);
    }

    // --- persistent (NBT) uniform entry -------------------------------------
    {
        BlockIdsResolver ids = identity_resolver(0);
        ids.resolve_persistent = [](const NbtValue& nbt) {
            const NbtValue* name = nbt.find("name");
            if (!name || name->str != "test:block") return 0u;
            const NbtValue* states = nbt.find("states");
            if (!states) return 0u;
            const NbtValue* facing = states->find("facing");
            if (!facing || facing->integer != -3) return 0u;
            return 42u;
        };
        std::vector<uint8_t> bytes = {8, 2, 0x00}; // 2 layers, persistent uniform
        auto entry = make_persistent_entry();
        bytes.insert(bytes.end(), entry.begin(), entry.end());
        bytes.push_back(0x01); // layer 2: runtime uniform header
        append_var_i32(bytes, 7);
        bytes.push_back(0xAA);
        size_t consumed = 0;
        SubChunk section = SubChunk::decode_prefix(bytes.data(), bytes.size(), ids, consumed);
        CHECK(section.runtime_id(0, 1, 2, 3).value_or(0) == 42);
        CHECK(section.runtime_id(1, 1, 2, 3).value_or(0) == 7);
        CHECK(consumed == bytes.size() - 1);
    }

    // --- legacy version skips payload ---------------------------------------
    {
        std::vector<uint8_t> bytes(1 + kLegacyPayloadBytes, 0);
        bytes[0] = 2;
        size_t consumed = 0;
        SubChunk section = SubChunk::decode_prefix(bytes.data(), bytes.size(),
                                                   identity_resolver(7), consumed);
        CHECK(section.has_no_storages());
        CHECK(consumed == bytes.size());
        CHECK(section.block_at(0, 0, 0, 7) == 7);
    }

    // --- unknown width reads uniform air ------------------------------------
    {
        std::vector<uint8_t> bytes = {8, 1, 0x0F, 0x55}; // header bits=7 runtime
        size_t consumed = 0;
        SubChunk section = SubChunk::decode_prefix(bytes.data(), bytes.size(),
                                                   identity_resolver(3), consumed);
        CHECK(section.runtime_id(0, 0, 0, 0).value_or(0) == 3);
        CHECK(consumed == 3);
    }

    // --- v9 y_index ----------------------------------------------------------
    {
        std::vector<uint8_t> bytes = {9, 1, 0xFE, 0x01};
        append_var_i32(bytes, 11); // y_index byte 0xFE = -2 as i8
        size_t consumed = 0;
        SubChunk section = SubChunk::decode_prefix(bytes.data(), bytes.size(),
                                                   identity_resolver(0), consumed);
        CHECK(section.y_index().has_value());
        CHECK(section.y_index().value() == -2);
        CHECK(section.runtime_id(0, 0, 0, 0).value_or(0) == 11);
        CHECK(consumed == bytes.size());
    }

    // --- encode/decode roundtrip --------------------------------------------
    {
        std::array<uint32_t, kBlocksPerSubChunk> cells{};
        for (size_t i = 0; i < cells.size(); ++i) cells[i] = (i % 7 == 0) ? 5 : 2;
        SubChunk original = SubChunk::from_runtime_ids(cells);
        auto wire = encode_subchunk_v8(original, [](uint32_t v) { return v; });
        size_t consumed = 0;
        SubChunk decoded = SubChunk::decode_prefix(wire.data(), wire.size(),
                                                   identity_resolver(0), consumed);
        CHECK(decoded.blocks_match(original));
        CHECK(consumed == wire.size());
    }

    // --- biome column fallback + extrusion -----------------------------------
    {
        // Slot0 uniform biome 5; slot1 empty marker 0xFE; slot2 missing.
        std::vector<uint8_t> bytes;
        bytes.push_back(0x00); // field 0 -> uniform
        append_var_i32(bytes, 5);
        bytes.push_back(0xFE); // field 0x7F -> empty
        auto column = DecodedBiomeColumn::decode(
            -4, 3, bytes.data(), bytes.size(), 1,
            [](uint16_t id) { return static_cast<uint32_t>(id); });
        CHECK(column.size() == 3);
        CHECK(column.storage(-4)->runtime_id(0, 0, 0) == 5);
        CHECK(column.storage(-3)->runtime_id(3, 3, 3) == 5); // extruded top layer
        CHECK(column.storage(-2)->runtime_id(15, 15, 15) == 5);
    }
    {
        // Slot0 empty (fallback), slot1 uniform 9.
        std::vector<uint8_t> bytes;
        bytes.push_back(0xFE);
        bytes.push_back(0x00);
        append_var_i32(bytes, 9);
        auto column = DecodedBiomeColumn::decode(
            0, 2, bytes.data(), bytes.size(), 1,
            [](uint16_t id) { return static_cast<uint32_t>(id); });
        CHECK(column.storage(0)->runtime_id(0, 0, 0) == 1); // default biome
        CHECK(column.storage(1)->runtime_id(0, 0, 0) == 9);
    }

    // --- light nibble storage -------------------------------------------------
    {
        auto storage = LightNibbleStorage::uniform(15);
        CHECK(storage.has_value());
        CHECK(storage->get(123) == 15);
        CHECK(storage->set(123, 3).value_or(false));
        CHECK(storage->get(123) == 3);
        CHECK(storage->get(122) == 15);
        CHECK(!storage->is_uniform());
        CHECK(storage->allocated_bytes() == kPackedLightBytes);
        CHECK(storage->set(123, 15).value_or(false));
        CHECK(storage->is_uniform()); // collapsed back
        CHECK(!LightNibbleStorage::uniform(16).has_value());
        CHECK(!storage->set(0, 16).has_value());
    }

    // --- chunk store addressing + updates --------------------------------------
    {
        BlockRegistry registry = make_builtin_registry();
        ChunkStore store(registry);
        uint32_t stone = registry.canonical_id("minecraft:stone");
        uint32_t dirt = registry.canonical_id("minecraft:dirt");
        CHECK(store.set_block(0, -1, 64, -1, stone));
        CHECK(store.block_at(0, -1, 64, -1) == stone);
        CHECK(store.block_at(0, -2, 64, -2) == registry.air_id());
        CHECK(store.set_block(0, 16, 64, 0, dirt));
        CHECK(store.block_at(0, 16, 64, 0) == dirt);
        CHECK(store.column_count() == 2); // (-1,-1) and (1,0) columns so far
        size_t changed = store.apply_block_updates(
            0, {BlockUpdate{-1, 65, -1, 0, dirt}, BlockUpdate{-1, 65, -1, 0, dirt}});
        CHECK(changed == 1);
        CHECK(store.block_at(0, -1, 65, -1) == dirt);
        // Out-of-range Y rejected for overworld.
        CHECK(!store.set_block(0, 0, 400, 0, stone));
        CHECK(!store.set_block(0, 0, -65, 0, stone));
        CHECK(store.set_block(0, 0, -64, 0, stone));
        CHECK(store.set_block(0, 0, 319, 0, stone));
        CHECK(store.column_count() == 3); // (0,0) column added by boundary writes
    }

    // --- decode_column with concatenated sections ------------------------------
    {
        BlockRegistry registry = make_builtin_registry();
        ChunkStore store(registry);
        uint32_t stone = registry.canonical_id("minecraft:stone");
        uint32_t dirt = registry.canonical_id("minecraft:dirt");
        std::vector<uint8_t> payload;
        for (uint32_t v : {stone, dirt}) {
            SubChunk section = SubChunk::from_runtime_ids(
                [&] { std::array<uint32_t, kBlocksPerSubChunk> a{}; a.fill(v); return a; }());
            auto wire = encode_subchunk_v8(section, [](uint32_t x) { return x; });
            payload.insert(payload.end(), wire.begin(), wire.end());
        }
        BlockIdsResolver ids = identity_resolver(0);
        size_t consumed = 0;
        size_t installed = store.decode_column({0, 0, 0}, 4, payload.data(), payload.size(),
                                               ids, &consumed);
        CHECK(installed == 2);
        CHECK(consumed == payload.size());
        CHECK(store.block_at(0, 0, 64, 0) == stone);
        CHECK(store.block_at(0, 0, 80, 0) == dirt);
    }

    // --- light solver ------------------------------------------------------------
    {
        BlockRegistry registry = make_builtin_registry();
        ChunkStore store(registry);
        uint32_t stone = registry.canonical_id("minecraft:stone");
        uint32_t glow = registry.canonical_id("minecraft:glowstone");
        for (int x = 0; x < 16; ++x)
            for (int z = 0; z < 16; ++z) {
                store.set_block(0, x, 63, z, stone);
                if (x >= 10) store.set_block(0, x, 70, z, stone); // ceiling over east half
            }
        store.set_block(0, 2, 66, 2, glow);
        LightSolveStats stats = solve_light_region(store, 0, {0, 60, 0}, {15, 72, 15});
        CHECK(stats.cells_changed > 0);
        CHECK(store.light_at(0, 5, 65, 5, true) == 15);   // open sky column
        CHECK(store.light_at(0, 12, 65, 12, true) < 15);  // shaded under ceiling
        CHECK(store.light_at(0, 2, 65, 2, false) > 0);    // glowstone spill
    }
}
