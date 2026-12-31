#include "core/Buffer.h"
#include "core/Crypto.h"
#include "core/Nbt.h"
#include "core/Zip.h"
#include "net/BatchCodec.h"
#include "net/Jwt.h"
#include "net/Packets.h"
#include "world/Chunk.h"
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

using namespace obsidian;

static int failures = 0;
static int checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

void testBuffer() {
    Writer w;
    w.varu32(0); w.varu32(127); w.varu32(128); w.varu32(3000000);
    w.u16be(0x1234); w.i32le(-42); w.string("Obsidian");
    Reader r(w.data());
    CHECK(r.varu32() == 0);
    CHECK(r.varu32() == 127);
    CHECK(r.varu32() == 128);
    CHECK(r.varu32() == 3000000);
    CHECK(r.u16be() == 0x1234);
    CHECK(r.i32le() == -42);
    CHECK(r.string() == "Obsidian");
    CHECK(r.remaining() == 0);
}

void testCrypto() {
    auto k1 = std::make_unique<crypto::EcKey>();
    auto k2 = std::make_unique<crypto::EcKey>();
    CHECK(k1->generateP384());
    CHECK(k2->generateP384());
    auto pub1 = k1->publicKeyDer();
    auto pub2 = k2->publicKeyDer();
    CHECK(pub1.size() > 80 && pub2.size() > 80);
    uint8_t s1[48]{}, s2[48]{};
    CHECK(k1->ecdhP384(*k2, s1));
    CHECK(k2->ecdhP384(*k1, s2));
    CHECK(std::memcmp(s1, s2, 48) == 0);

    uint8_t msgHash[48];
    crypto::sha384(reinterpret_cast<const uint8_t*>("hello"), 5, msgHash);
    std::vector<uint8_t> sig;
    CHECK(k1->signP384(std::span<const uint8_t>(msgHash, 48), sig));
    CHECK(crypto::verifyEcdsaP384(pub1, std::span<const uint8_t>(msgHash, 48), sig));
    uint8_t bad[48]; std::memcpy(bad, msgHash, 48); bad[0] ^= 1;
    CHECK(!crypto::verifyEcdsaP384(pub1, std::span<const uint8_t>(bad, 48), sig));

    auto raw = crypto::randomBytes(100);
    auto b64 = crypto::base64Encode(raw);
    CHECK(crypto::base64Decode(b64) == raw);
}

void testZip() {
    std::vector<uint8_t> data(4096);
    for (size_t i = 0; i < data.size(); ++i) data[i] = uint8_t((i * 7) % 13);
    std::vector<uint8_t> comp, out;
    CHECK(zip::rawDeflate(data, comp));
    CHECK(comp.size() < data.size());
    CHECK(zip::rawInflate(comp, out));
    CHECK(out == data);
    std::vector<uint8_t> zcomp, zout;
    CHECK(zip::deflate(data, zcomp));
    CHECK(zip::inflate(zcomp, zout));
    CHECK(zout == data);
}

void testBatchCodec() {
    net::BatchCodec codec;
    uint8_t key[32];
    for (int i = 0; i < 32; ++i) key[i] = uint8_t(i);
    codec.enableEncryption(key);
    std::vector<std::vector<uint8_t>> packets = {
        {0x01, 0x02, 0x03},
        std::vector<uint8_t>(2000, 0xab),
        {0xff, 0x00}
    };
    auto encoded = codec.encode(packets);
    CHECK(encoded[0] == 0xfe);
    std::vector<std::vector<uint8_t>> decoded;
    std::string err;
    CHECK(codec.decode(encoded, decoded, &err));
    if (!err.empty()) std::fprintf(stderr, "batch err: %s\n", err.c_str());
    CHECK(decoded.size() == packets.size());
    for (size_t i = 0; i < decoded.size() && i < packets.size(); ++i) CHECK(decoded[i] == packets[i]);
    // Tamper with ciphertext -> checksum failure
    auto bad = encoded;
    bad[bad.size() / 2] ^= 0x01;
    net::BatchCodec codec2;
    codec2.enableEncryption(key);
    CHECK(!codec2.decode(bad, decoded));
}

void testNbt() {
    nbt::Value root = {{"name", "Obsidian"}, {"count", 42}, {"neg", -7},
                       {"nums", nbt::Value::array({1, 2, 3})},
                       {"child", {{"ok", true}, {"pi", 3.5}}}};
    auto bytes = nbt::serialize(root);
    size_t consumed = 0;
    auto parsed = nbt::parse(bytes, &consumed);
    CHECK(consumed == bytes.size());
    CHECK(parsed["name"] == "Obsidian");
    CHECK(parsed["count"] == 42);
    CHECK(parsed["neg"] == -7);
    CHECK(parsed["nums"][2] == 3);
    CHECK(parsed["child"]["ok"] == 1);
}

void testJwt() {
    crypto::EcKey key;
    CHECK(key.generateP384());
    net::LoginIdentity id;
    id.displayName = "ObsidianTester";
    id.serverAddress = "play.example:19132";
    std::string selfId;
    auto req = net::makeLoginRequest(id, key, 123456, &selfId);
    CHECK(req.size() > 500);
    int32_t chainLen = 0;
    std::memcpy(&chainLen, req.data(), 4);
    CHECK(chainLen > 200 && size_t(chainLen + 8) <= req.size());
    nlohmann::json chain = nlohmann::json::parse(req.begin() + 4, req.begin() + 4 + chainLen - 1);
    CHECK(chain.contains("Token"));
    nlohmann::json hdr, claims; std::vector<uint8_t> sig; std::string input;
    CHECK(net::parseJwt(chain["Token"].get<std::string>(), hdr, claims, sig, input));
    CHECK(hdr["alg"] == "ES384");
    auto pubDer = crypto::base64Decode(hdr["x5u"].get<std::string>());
    uint8_t hash[48]; crypto::sha384(reinterpret_cast<const uint8_t*>(input.data()), input.size(), hash);
    CHECK(crypto::verifyEcdsaP384(pubDer, std::span<const uint8_t>(hash, 48), sig));
    int32_t rawLen = 0;
    std::memcpy(&rawLen, req.data() + 4 + chainLen, 4);
    CHECK(rawLen > 200);
    CHECK(net::parseJwt(std::string(req.begin() + 8 + chainLen, req.begin() + 8 + chainLen + rawLen), hdr, claims, sig, input));
    CHECK(claims["ThirdPartyName"] == "ObsidianTester");
    CHECK(claims["SelfSignedId"] == selfId);
    CHECK(claims["ClientRandomId"] == 123456);
    CHECK(claims["GameVersion"] == "1.26.70");
    CHECK(crypto::base64Decode(claims["SkinData"].get<std::string>()).size() == 64 * 64 * 4);
    CHECK(chain["Token"].get<std::string>().size() > 100);
    CHECK(net::parseJwt(chain["Token"].get<std::string>(), hdr, claims, sig, input));
    CHECK(claims.contains("cpk") && !claims.contains("clientPublicKey"));

    // Exact Bedrock/gophertunnel SelfSignedId test vectors
    CHECK(net::deriveSelfSignedId(0x0102030405060708LL, "audit-device-id") == "62c686b6-9dd2-3c26-ac8d-6da654ca1b3f");
    CHECK(net::deriveSelfSignedId(-1, "audit-device-id") == "3e6f158c-edd9-3059-b123-396df53ce814");
    CHECK(net::deriveSelfSignedId(INT64_MIN, "audit-device-id") == "5edb9ba0-4706-3dd7-a52b-24e7790f4d98");
    CHECK(net::deriveSelfSignedId(INT64_MAX, "audit-device-id") == "8c2bc487-6daa-3b9b-8116-dfda6d1a32ce");
    CHECK(net::deriveSelfSignedId(0, "audit-device-id") == "6e6069e0-2a0c-3fca-97bd-72c46440d781");
    CHECK(net::deriveSelfSignedId(0x0102030405060708LL, std::string("device-\xc3\xa9\0tail", 14)) == "aff3d1b5-6181-3b7d-b232-d537b387d064");
    CHECK(net::deriveSelfSignedId(0x0102030405060708LL, "00112233445566778899aabbccddeeff") == "838a88a9-913f-32d3-8ab3-a5dc55cc55a0");
}

void testPackets() {
    net::PlayerAuthInput in;
    in.position = {1, 2, 3};
    in.setFlag(net::InputFlag::Jumping, true);
    in.setFlag(net::InputFlag::Sprinting, true);
    auto bytes = net::serializePacket(in);
    Reader r(bytes);
    CHECK(r.varu32() == uint32_t(net::PacketId::IDPlayerAuthInput));
    net::PlayerAuthInput out; out.decode(r);
    CHECK(out.position.x == 1 && out.position.y == 2 && out.position.z == 3);
    CHECK(out.inputFlags.size() == 2);
}

void testZigzagAndChunk() {
    Writer w;
    w.vari32(0); w.vari32(-1); w.vari32(1); w.vari32(-100000); w.vari32(2147483647);
    Reader r(w.data());
    CHECK(r.vari32() == 0);
    CHECK(r.vari32() == -1);
    CHECK(r.vari32() == 1);
    CHECK(r.vari32() == -100000);
    CHECK(r.vari32() == 2147483647);

    // Cinnabar fixture: two uniform v9 sub-chunks + 2 biome storages + border block count.
    std::vector<uint8_t> payload = {9, 1, 0, 1, 2, 9, 1, 1, 1, 7 << 1, 1, 4 << 1, 0xff, 0};
    obsidian::world::Chunk chunk;
    CHECK(obsidian::world::decodeLevelChunk(0, 0, 0, 2, payload, 0, chunk));
    CHECK(chunk.ready);
    CHECK(chunk.subChunks.size() == 2);
    CHECK(chunk.blockAt(0, 3, 5, 7) == 1);
    CHECK(chunk.blockAt(1, 3, 5, 7) == 7);
    CHECK(chunk.biomes.biomeAt(0, 0, 0, 0) == 4);

    // Packed storage round-trip with 4 bits (palette of 7 entries).
    obsidian::world::PalettedStorage s = obsidian::world::PalettedStorage::uniform(0);
    s.repack(4);
    for (int i = 0; i < 4096; ++i) s.set(i, uint32_t(i % 7) + 1);
    for (int i = 0; i < 4096; ++i) CHECK(s.get(i) == uint32_t(i % 7) + 1);
}

int main() {
    testZigzagAndChunk();
    testBuffer();
    testCrypto();
    testZip();
    testBatchCodec();
    testNbt();
    testJwt();
    testPackets();
    std::printf("tests: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
