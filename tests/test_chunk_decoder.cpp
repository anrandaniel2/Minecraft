#include "engine/core/test/test.h"
#include "world/chunks/chunk_decoder.h"
#include "world/blocks/block_registry.h"
#include "engine/core/encoding/byte_stream.h"
#include "engine/core/encoding/varint.h"

#include <vector>
#include <cstdint>

using namespace obsidian::world;
using namespace obsidian::encoding;

OBS_TEST(chunk_decode_zlib_v9_uniform) {
    BlockRegistry::instance().loadDefaults();
    // LevelChunk for chunk (0,0), 1 v9 subchunk (sectionY=0, uniform runtime id 2 = stone),
    // zlib-compressed payload, ClientBiomeUpdate=true.
    static const uint8_t pkt[] = {
        0x00, 0x00, 0x00, 0x01, 0x00, 0x0d,
        0x78, 0xda, 0xe3, 0x64, 0x64, 0x60, 0x64, 0x01, 0x00, 0x00, 0x3c, 0x00, 0x10,
        0x01
    };
    ChunkDecodeOptions o;
    o.hasClientBiomeUpdate = true;
    auto res = decode_level_chunk(pkt, sizeof(pkt), o);
    OBS_CHECK(res.ok);
    OBS_CHECK(res.compressed);
    OBS_CHECK(res.hasBiomes);
    OBS_CHECK_EQ(res.column.pos().x, 0);
    OBS_CHECK_EQ(res.column.pos().z, 0);
    OBS_CHECK_EQ(res.column.block_at(0, 0, 0), 2u);
    OBS_CHECK_EQ(res.column.block_at(15, 15, 15), 2u);
    OBS_CHECK_EQ(res.column.block_at(0, 16, 0), 0u); // next section is air
}

OBS_TEST(chunk_decode_two_layers_waterlogged) {
    BlockRegistry::instance().loadDefaults();
    // Build a v9 subchunk with 2 storage layers:
    //   layer 0: 1-bit palette [air(0), stone(2)], index 0 -> stone
    //   layer 1: 1-bit palette [air(0), water(24)], index 0 -> water
    // => stone at (0, 0, 0) becomes waterlogged.
    uint32_t stone = BlockRegistry::instance().runtimeId("minecraft:stone");
    uint32_t water = BlockRegistry::instance().runtimeId("minecraft:water");
    ByteWriter blob;
    blob.u8(9);   // version
    blob.u8(2);   // storageCount
    blob.i8(0);   // sectionY = 0

    auto writeLayer = [&](int32_t nonAir) {
        blob.u8(3); // (1 << 1) | 1 -> 1 bit/block
        for (uint32_t i = 0; i < 128; ++i) blob.u32(i == 0 ? 1u : 0u);
        write_varuint32(blob, 2);
        write_varint32(blob, 0);      // air
        write_varint32(blob, nonAir); // stone or water
    };
    writeLayer((int32_t)stone);
    writeLayer((int32_t)water);

    ChunkColumn col;
    std::string err;
    OBS_CHECK(decode_chunk_blob(blob.data().data(), blob.size(), col, ChunkDecodeOptions{}, err));
    OBS_CHECK_EQ(col.block_at(0, 0, 0), stone);
    OBS_CHECK_EQ(col.block_at(1, 0, 0), 0u);
    OBS_CHECK(col.section(4).waterlogged(0, 0, 0));
    OBS_CHECK(!col.section(4).waterlogged(1, 0, 0));
}

OBS_TEST(chunk_decode_negative_section_y) {
    BlockRegistry::instance().loadDefaults();
    ByteWriter blob;
    blob.u8(9); blob.u8(1); blob.i8(-4); // bedrock-level section
    blob.u8(1); // uniform with explicit value
    write_varint32(blob, 2); // stone
    ChunkColumn col;
    std::string err;
    OBS_CHECK(decode_chunk_blob(blob.data().data(), blob.size(), col, ChunkDecodeOptions{}, err));
    OBS_CHECK_EQ(col.block_at(0, -64, 0), 2u);
    OBS_CHECK_EQ(col.block_at(0, -48, 0), 0u); // next section
}
