#include "engine/core/test/test.h"
#include "world/chunks/packed_storage.h"
#include "world/chunks/chunk_column.h"
#include "world/blocks/block_registry.h"
#include "world/streaming/chunk_manager.h"
#include "engine/core/encoding/byte_stream.h"
#include "engine/core/encoding/varint.h"

#include <vector>
#include <cstdint>

using namespace obsidian::world;
using namespace obsidian::encoding;

OBS_TEST(packed_storage_uniform_air) {
    BlockStorage s(0);
    OBS_CHECK(s.is_uniform());
    OBS_CHECK_EQ(s.uniform_value(), 0u);
    std::vector<uint32_t> out;
    s.expand(out);
    OBS_CHECK_EQ(out.size(), 4096u);
    for (uint32_t v : out) OBS_CHECK_EQ(v, 0u);
}

OBS_TEST(packed_storage_set_one_block) {
    BlockStorage s(0);
    s.set(5, 5, 5, 42);
    OBS_CHECK(!s.is_uniform());
    OBS_CHECK_EQ(s.valueAt(5, 5, 5), 42u);
    // Others remain air.
    OBS_CHECK_EQ(s.valueAt(0, 0, 0), 0u);
    OBS_CHECK_EQ(s.valueAt(15, 15, 15), 0u);
}

OBS_TEST(packed_storage_gradient_roundtrip) {
    // Store value == localIndex at every cell. 4096 distinct values => 12
    // bits/block, which exercises word-spanning packing across 64-bit words.
    BlockStorage s(0);
    for (uint32_t L = 0; L < 4096; ++L) {
        uint32_t lx = L & 15, ly = (L >> 4) & 15, lz = (L >> 8) & 15;
        s.set(lx, ly, lz, L);
    }
    OBS_CHECK_EQ(s.palette_size(), 4096u);
    std::vector<uint32_t> out;
    s.expand(out);
    for (uint32_t L = 0; L < 4096; ++L)
        OBS_CHECK_EQ(out[BlockStorage::localIndex(L & 15, (L >> 4) & 15, (L >> 8) & 15)], L);

    // Serialize / deserialize and verify identical content.
    ByteWriter w;
    s.serialize(w);
    ByteReader r(w.data().data(), w.size());
    BlockStorage s2 = BlockStorage::deserialize(r);
    std::vector<uint32_t> out2;
    s2.expand(out2);
    for (uint32_t L = 0; L < 4096; ++L)
        OBS_CHECK_EQ(out2[BlockStorage::localIndex(L & 15, (L >> 4) & 15, (L >> 8) & 15)], L);
}

OBS_TEST(packed_storage_growth) {
    // Start uniform, then introduce many distinct values and ensure growth.
    BlockStorage s(7); // uniform value 7
    OBS_CHECK_EQ(s.valueAt(0, 0, 0), 7u);
    for (uint32_t i = 0; i < 200; ++i) s.set(i & 15, (i >> 4) & 15, (i >> 8) & 15, 1000 + i);
    std::vector<uint32_t> out;
    s.expand(out);
    for (uint32_t i = 0; i < 200; ++i) {
        uint32_t x = i & 15, y = (i >> 4) & 15, z = (i >> 8) & 15;
        OBS_CHECK_EQ(out[BlockStorage::localIndex(x, y, z)], 1000 + i);
    }
}

OBS_TEST(biome_storage_4x4x4) {
    // BiomeStorage operates in 4x4x4 cell coordinates (0..3).
    BiomeStorage b(1); // default plains
    b.set(0, 0, 0, 20);
    b.set(3, 3, 3, 5);
    OBS_CHECK_EQ(b.valueAt(0, 0, 0), 20u);
    OBS_CHECK_EQ(b.valueAt(3, 3, 3), 5u);
    OBS_CHECK_EQ(b.valueAt(1, 0, 0), 1u); // other cells unchanged
    // Round-trip through the wire format.
    ByteWriter w;
    b.serialize(w);
    ByteReader r(w.data().data(), w.size());
    BiomeStorage b2 = BiomeStorage::deserialize(r);
    OBS_CHECK_EQ(b2.valueAt(0, 0, 0), 20u);
    OBS_CHECK_EQ(b2.valueAt(3, 3, 3), 5u);
}

OBS_TEST(block_registry_defaults) {
    auto& reg = BlockRegistry::instance();
    reg.loadDefaults();
    OBS_CHECK_EQ(reg.runtimeId("minecraft:air"), 0u);
    const BlockDef* stone = reg.byId(reg.runtimeId("minecraft:stone"));
    OBS_CHECK(stone != nullptr);
    OBS_CHECK(stone->solid);
    OBS_CHECK(stone->opaque);
    const BlockDef* water = reg.byId(reg.runtimeId("minecraft:water"));
    OBS_CHECK(water->liquid);
    OBS_CHECK(!water->solid);
    const BlockDef* glass = reg.byId(reg.runtimeId("minecraft:glass"));
    OBS_CHECK(glass->transparency == Transparency::Transparent);
    OBS_CHECK(!glass->opaque);
    OBS_CHECK(reg.size() >= 50);
}

OBS_TEST(chunk_column_set_get) {
    ChunkColumn col;
    col.set_pos({3, -2});
    col.set_block_at(48, 40, -31, 2); // stone runtime id
    OBS_CHECK_EQ(col.block_at(48, 40, -31), 2u);
    // Local coordinate mapping inside the column.
    OBS_CHECK_EQ(col.block_at(48, 40, -32), 0u); // different z column -> air
    col.set_block_light_at(48, 40, -31, 11);
    OBS_CHECK_EQ(col.block_light_at(48, 40, -31), 11u);
    col.set_sky_light_at(48, 40, -31, 4);
    OBS_CHECK_EQ(col.sky_light_at(48, 40, -31), 4u);
    col.set_biome_at(48, 40, -31, 7);
    OBS_CHECK_EQ(col.biome_at(48, 40, -31), 7u);
}

OBS_TEST(chunk_manager_world_view) {
    ChunkManager mgr;
    BlockRegistry::instance().loadDefaults();
    // Stone runtime id from the default registry.
    uint32_t stone = BlockRegistry::instance().runtimeId("minecraft:stone");
    ChunkColumn& col = mgr.get_or_create(0, 0);
    col.set_block_at(0, 20, 0, stone);
    col.set_residency(ChunkResidency::Resident);

    OBS_CHECK_EQ(mgr.block(0, 20, 0), stone);
    OBS_CHECK(mgr.is_solid(0, 20, 0));
    OBS_CHECK(!mgr.is_solid(0, 21, 0));    // air above
    OBS_CHECK(mgr.is_transparent(0, 21, 0));
    OBS_CHECK(!mgr.is_transparent(0, 20, 0));

    // Outside loaded chunks reads as air / not solid.
    OBS_CHECK_EQ(mgr.block(1000, 20, 1000), 0u);
    OBS_CHECK(!mgr.is_solid(1000, 20, 1000));
}

OBS_TEST(packed_storage_bedrock_wire_fixtures) {
    // Exact Bedrock v9 singleton runtime palette fixture:
    // [version 9][storages 1][sectionY -1][header 0x01][zigzag(5)]
    static const uint8_t singleton[] = { 9, 1, 0xff, 1, 10 };
    ByteReader r1(singleton, sizeof(singleton));
    r1.u8(); r1.u8(); r1.u8(); // subchunk header
    BlockStorage s1 = BlockStorage::deserialize(r1, RuntimeIdEncoding::ZigZagVarInt);
    OBS_CHECK(s1.is_uniform());
    OBS_CHECK_EQ((uint32_t)s1.uniform_value(), 5u);

    // v8 runtime palette, 1 bit/block, 128 u32 words with word[0] = 1
    // => local index 0 = palette[1], local index 1 = palette[0].
    std::vector<uint8_t> buf = { 8, 1, 3 };
    for (int i = 0; i < 128; ++i) {
        uint32_t w = (i == 0) ? 1u : 0u;
        buf.push_back((uint8_t)(w & 0xff));
        buf.push_back((uint8_t)((w >> 8) & 0xff));
        buf.push_back((uint8_t)((w >> 16) & 0xff));
        buf.push_back((uint8_t)((w >> 24) & 0xff));
    }
    // paletteLen=3, zigzag(2)=4, zigzag(0)=0, zigzag(1)=2
    buf.insert(buf.end(), { 3, 4, 0, 2 });
    ByteReader r2(buf.data(), buf.size());
    r2.u8(); r2.u8();
    BlockStorage s2 = BlockStorage::deserialize(r2, RuntimeIdEncoding::ZigZagVarInt);
    OBS_CHECK_EQ((uint32_t)s2.valueAt(0, 0, 0), 0u); // palette[1] = 0 (air)
    OBS_CHECK_EQ((uint32_t)s2.valueAt(1, 0, 0), 2u); // palette[0] = 2 (stone)
    OBS_CHECK_EQ((uint32_t)s2.valueAt(2, 0, 0), 2u);

    // Re-serialize and confirm byte-for-byte equality with the wire fixture.
    ByteWriter w;
    s2.serialize(w, RuntimeIdEncoding::ZigZagVarInt);
    OBS_CHECK_EQ(w.size(), buf.size() - 2); // minus subchunk version + storageCount
    for (size_t i = 0; i < w.size(); ++i)
        OBS_CHECK_EQ(w.data()[i], buf[i + 2]);
}
