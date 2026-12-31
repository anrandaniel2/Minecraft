#include "engine/application.h"
#include "engine/input.h"
#include "engine/settings.h"
#include "generation/generator.h"
#include "protocol/bedrock.h"
#include "renderer/image.h"
#include "resources/compression.h"
#include "resources/pack.h"
#include "resources/texture.h"
#include "world/chunk.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#ifndef _WIN32
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace {

#define CHECK(condition) do { if (!(condition)) { \
    std::cerr << __func__ << ": check failed at line " << __LINE__ << ": " #condition "\n"; \
    return false; } } while (false)

void put_be16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>(value >> 8));
    out.push_back(static_cast<std::uint8_t>(value));
}
void put_be64(std::vector<std::uint8_t>& out, std::uint64_t value) {
    for (int shift = 56; shift >= 0; shift -= 8) out.push_back(static_cast<std::uint8_t>(value >> shift));
}
std::vector<std::uint8_t> bytes_of(const std::string& value) {
    return {value.begin(), value.end()};
}
std::vector<std::uint8_t> read_bytes(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}
void put_le16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>(value));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
}
void put_le32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) out.push_back(static_cast<std::uint8_t>(value >> shift));
}
struct TestZipEntry {
    std::string name;
    std::vector<std::uint8_t> data;
    bool deflate = false;
};
std::vector<std::uint8_t> raw_stored_deflate(const std::vector<std::uint8_t>& data) {
    std::vector<std::uint8_t> result{0x01};
    const auto size = static_cast<std::uint16_t>(data.size());
    put_le16(result, size);
    put_le16(result, static_cast<std::uint16_t>(~size));
    result.insert(result.end(), data.begin(), data.end());
    return result;
}
std::vector<std::uint8_t> make_test_zip(const std::vector<TestZipEntry>& entries) {
    std::vector<std::uint8_t> body, central;
    for (const auto& entry : entries) {
        const auto payload = entry.deflate ? raw_stored_deflate(entry.data) : entry.data;
        const auto crc = obsidian::resources::crc32(entry.data.data(), entry.data.size());
        const auto local_offset = static_cast<std::uint32_t>(body.size());
        put_le32(body, 0x04034b50);
        put_le16(body, 20); put_le16(body, 0); put_le16(body, entry.deflate ? 8 : 0);
        put_le16(body, 0); put_le16(body, 0); put_le32(body, crc);
        put_le32(body, static_cast<std::uint32_t>(payload.size()));
        put_le32(body, static_cast<std::uint32_t>(entry.data.size()));
        put_le16(body, static_cast<std::uint16_t>(entry.name.size())); put_le16(body, 0);
        body.insert(body.end(), entry.name.begin(), entry.name.end());
        body.insert(body.end(), payload.begin(), payload.end());
        put_le32(central, 0x02014b50);
        put_le16(central, 20); put_le16(central, 20); put_le16(central, 0);
        put_le16(central, entry.deflate ? 8 : 0); put_le16(central, 0); put_le16(central, 0);
        put_le32(central, crc); put_le32(central, static_cast<std::uint32_t>(payload.size()));
        put_le32(central, static_cast<std::uint32_t>(entry.data.size()));
        put_le16(central, static_cast<std::uint16_t>(entry.name.size()));
        put_le16(central, 0); put_le16(central, 0); put_le16(central, 0); put_le16(central, 0);
        put_le32(central, 0); put_le32(central, local_offset);
        central.insert(central.end(), entry.name.begin(), entry.name.end());
    }
    std::vector<std::uint8_t> result = body;
    const auto central_offset = static_cast<std::uint32_t>(body.size());
    result.insert(result.end(), central.begin(), central.end());
    put_le32(result, 0x06054b50); put_le16(result, 0); put_le16(result, 0);
    put_le16(result, static_cast<std::uint16_t>(entries.size()));
    put_le16(result, static_cast<std::uint16_t>(entries.size()));
    put_le32(result, static_cast<std::uint32_t>(central.size())); put_le32(result, central_offset);
    put_le16(result, 0);
    return result;
}
void write_bytes(const std::filesystem::path& path, const std::vector<std::uint8_t>& bytes) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

bool test_storage_and_terrain() {
    obsidian::PalettedStorage storage;
    std::array<std::uint32_t, obsidian::kBlocksPerSubChunk> values{};
    values[0] = 1;
    values[123] = 2;
    values[4095] = 3;
    storage = obsidian::PalettedStorage::from_runtime_ids(values);
    CHECK(storage.runtime_id_linear(0) == 1);
    CHECK(storage.runtime_id_linear(123) == 2);
    CHECK(storage.runtime_id_linear(4095) == 3);
    CHECK(storage.set_runtime_id(2, 3, 4, 7));
    CHECK(storage.runtime_id(2, 3, 4) == 7);
    CHECK(!storage.set_runtime_id(16, 0, 0, 1));

    obsidian::WorldOptions options;
    options.seed = 867530900;
    options.generate_structures = false;
    obsidian::TerrainGenerator generator(options);
    const obsidian::ChunkKey key{0, -1, -1};
    const auto chunk = generator.generate_chunk(key);
    for (const auto& [x, y, z] : std::array<std::array<int, 3>, 8>{{
             {{-16, -1, -16}}, {{-1, 0, -1}}, {{-1, 44, -1}}, {{-1, 60, -1}},
             {{-16, 20, -1}}, {{-1, 70, -16}}, {{-8, 45, -8}}, {{-1, 1, -1}}}}) {
        CHECK(chunk.get_block(x, y, z) == generator.block_at(x, y, z));
    }
    return true;
}

bool test_protocol() {
    for (const std::uint32_t value : {0u, 1u, 127u, 128u, 300u, 0xffffffffu}) {
        std::vector<std::uint8_t> encoded;
        obsidian::protocol::append_var_uint(encoded, value);
        obsidian::protocol::WireReader reader(encoded.data(), encoded.size());
        std::uint32_t decoded = 0;
        CHECK(reader.var_uint(decoded) && decoded == value && reader.remaining() == 0);
    }
    for (const std::int32_t value : {0, 1, -1, 63, -64, 100000, -100000}) {
        std::vector<std::uint8_t> encoded;
        obsidian::protocol::append_var_int(encoded, value);
        obsidian::protocol::WireReader reader(encoded.data(), encoded.size());
        std::int32_t decoded = 0;
        CHECK(reader.var_int(decoded) && decoded == value);
    }

    const obsidian::protocol::BedrockPacket packet{0x1234, 2, 1, {9, 8, 7}};
    const auto encoded = obsidian::protocol::encode_packet(packet);
    const auto decoded = obsidian::protocol::decode_packet(encoded.data(), encoded.size());
    CHECK(decoded && decoded->id == packet.id && decoded->sender_subclient == 2 &&
          decoded->target_subclient == 1 && decoded->payload == packet.payload);
    CHECK(!obsidian::protocol::decode_packet(encoded.data(), 2));

    const auto ping = obsidian::protocol::make_unconnected_ping(0x0102030405060708LL,
                                                                 0x1112131415161718ULL);
    CHECK(ping.size() == 33 && ping[0] == 0x01 && ping[1] == 1 && ping[8] == 8 &&
          ping[25] == 0x11 && ping[32] == 0x18);
    std::vector<std::uint8_t> pong{0x1c};
    put_be64(pong, 0x0102030405060708ULL);
    put_be64(pong, 0x2122232425262728ULL);
    pong.insert(pong.end(), obsidian::protocol::kRakNetMagic.begin(), obsidian::protocol::kRakNetMagic.end());
    const std::string motd = "MCPE;Test;1;1.0;0;10;";
    put_be16(pong, static_cast<std::uint16_t>(motd.size()));
    pong.insert(pong.end(), motd.begin(), motd.end());
    const auto decoded_pong = obsidian::protocol::decode_unconnected_pong(pong.data(), pong.size());
    CHECK(decoded_pong && decoded_pong->ping_time == 0x0102030405060708LL &&
          decoded_pong->server_guid == 0x2122232425262728ULL && decoded_pong->server_name == motd);
    CHECK(!obsidian::protocol::decode_unconnected_pong(pong.data(), pong.size() - 1));
    auto bad_pong = pong;
    bad_pong[17] ^= 1;
    CHECK(!obsidian::protocol::decode_unconnected_pong(bad_pong.data(), bad_pong.size()));

    const auto request1 = obsidian::protocol::make_open_connection_request_1(11, 1400);
    CHECK(request1.size() == 1372 && request1[0] == 0x05 && request1[17] == 11);
    const std::array<std::uint8_t, 7> address{4, 1, 2, 3, 4, 0x4f, 0xac};
    const auto request2 = obsidian::protocol::make_open_connection_request_2(0x0102030405060708ULL, 1400, address);
    CHECK(request2.size() == 34 && request2[0] == 0x07 &&
          std::equal(address.begin(), address.end(), request2.begin() + 17) &&
          request2[24] == 0x05 && request2[25] == 0x78 && request2[26] == 1);

    std::vector<std::uint8_t> reply1{0x06};
    reply1.insert(reply1.end(), obsidian::protocol::kRakNetMagic.begin(), obsidian::protocol::kRakNetMagic.end());
    put_be64(reply1, 0x2122232425262728ULL);
    reply1.push_back(0);
    put_be16(reply1, 1400);
    const auto decoded_reply1 = obsidian::protocol::decode_open_connection_reply_1(reply1.data(), reply1.size());
    CHECK(decoded_reply1 && decoded_reply1->server_guid == 0x2122232425262728ULL &&
          !decoded_reply1->security && decoded_reply1->mtu == 1400);
    reply1.back() = 0;
    CHECK(!obsidian::protocol::decode_open_connection_reply_1(reply1.data(), 20));

    std::vector<std::uint8_t> reply2{0x08};
    reply2.insert(reply2.end(), obsidian::protocol::kRakNetMagic.begin(), obsidian::protocol::kRakNetMagic.end());
    put_be64(reply2, 0x2122232425262728ULL);
    reply2.insert(reply2.end(), address.begin(), address.end());
    put_be16(reply2, 1400);
    reply2.push_back(0);
    const auto decoded_reply2 = obsidian::protocol::decode_open_connection_reply_2(reply2.data(), reply2.size());
    CHECK(decoded_reply2 && decoded_reply2->server_guid == 0x2122232425262728ULL &&
          decoded_reply2->client_address == address && decoded_reply2->mtu == 1400 &&
          !decoded_reply2->security);
    CHECK(!obsidian::protocol::decode_open_connection_reply_2(reply2.data(), reply2.size() - 1));
    return true;
}

bool test_resources_and_settings() {
    const std::string manifest_text = R"({"header":{"name":"Test Pack","version":[1,2,3]},"modules":[{"type":"resources"}]})";
    obsidian::resources::PackManifest manifest;
    CHECK(obsidian::resources::validate_manifest(bytes_of(manifest_text), manifest));
    CHECK(manifest.name == "Test Pack" && manifest.type == "resources" && manifest.version[2] == 3);
    CHECK(!obsidian::resources::validate_manifest(bytes_of("{not json"), manifest));

    const auto root = std::filesystem::path("build/test-resources");
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "pack/textures");
    std::ofstream(root / "pack/manifest.json") << manifest_text;
    std::ofstream(root / "pack/textures/test.txt") << "texture";
    obsidian::resources::PackManager manager;
    obsidian::resources::ResourcePack pack;
    std::string error;
    CHECK(manager.load_directory(root / "pack", pack, &error));
    CHECK(pack.manifest.name == "Test Pack" && pack.read("textures/test.txt") != nullptr);
    CHECK(pack.text("textures/test.txt") == "texture");
    CHECK(!manager.load_directory(root / "missing", pack, &error));

    std::filesystem::create_directories(root / "outer/inner");
    std::ofstream(root / "outer/inner/manifest.json") << manifest_text;
    obsidian::resources::ResourcePack nested_pack;
    CHECK(manager.load_directory(root / "outer", nested_pack, &error));
    CHECK(nested_pack.manifest.name == "Test Pack");

    const auto zip_path = root / "pack.zip";
    write_bytes(zip_path, make_test_zip({
        {"manifest.json", bytes_of(manifest_text), false},
        {"textures/test.txt", bytes_of("deflated texture"), true},
    }));
    obsidian::resources::ResourcePack zipped;
    CHECK(manager.load_zip(zip_path, zipped, &error));
    CHECK(zipped.text("textures/test.txt") == "deflated texture");
    auto malicious_zip = read_bytes(zip_path);
    std::size_t central = std::string::npos;
    for (std::size_t i = 0; i + 4 <= malicious_zip.size(); ++i) {
        if (malicious_zip[i] == 0x50 && malicious_zip[i + 1] == 0x4b &&
            malicious_zip[i + 2] == 0x01 && malicious_zip[i + 3] == 0x02) { central = i; break; }
    }
    CHECK(central != std::string::npos && central + 46 <= malicious_zip.size());
    for (int i = 0; i < 4; ++i) malicious_zip[central + 42 + i] = 0xff;
    const auto malicious_path = root / "malicious.zip";
    write_bytes(malicious_path, malicious_zip);
    CHECK(!manager.load_zip(malicious_path, zipped, &error));

    const std::array<std::uint32_t, 2> pixels{0x11223344u, 0xaabbccdu};
    const auto png_path = root / "texture.png";
    CHECK(obsidian::write_png(png_path, 2, 1, pixels.data()));
    const auto png = read_bytes(png_path);
    obsidian::resources::Image image;
    CHECK(obsidian::resources::decode_png(png, image, &error));
    CHECK(image.width == 2 && image.height == 1 && image.pixels.size() == 2 &&
          image.pixels[0] == pixels[0] && image.pixels[1] == pixels[1]);
    auto corrupt = png;
    corrupt[40] ^= 1;
    CHECK(!obsidian::resources::decode_png(corrupt, image));

    obsidian::Settings settings;
    settings.render_distance = 12;
    settings.show_fps = true;
    settings.vsync = false;
    settings.player_name = "Tester";
    const auto settings_path = root / "settings.ini";
    CHECK(settings.save(settings_path));
    obsidian::Settings loaded;
    CHECK(loaded.load(settings_path));
    CHECK(loaded.render_distance == 12 && loaded.show_fps && !loaded.vsync && loaded.player_name == "Tester");
    std::filesystem::remove_all(root);
    return true;
}

bool test_input() {
    CHECK(obsidian::key_from_name("RightAlt") == obsidian::Key::RightAlt);
    CHECK(obsidian::key_name(obsidian::Key::RightAlt) == "Right Alt");
    obsidian::InputState input;
    obsidian::InputEvent event;
    event.type = obsidian::InputEventType::TouchDown;
    event.pointer_id = 2;
    event.x = 10;
    event.y = 20;
    input.handle(event);
    CHECK(input.touch_pressed(2));
    input.end_frame();
    CHECK(!input.touch_pressed(2));
    event.type = obsidian::InputEventType::TouchMove;
    event.x = 15;
    event.y = 18;
    input.handle(event);
    CHECK(input.touch_dx(2) == 5.0f && input.touch_dy(2) == -2.0f);
    input.end_frame();
    CHECK(input.touch_dx(2) == 0.0f && input.touch_dy(2) == 0.0f);
    event.type = obsidian::InputEventType::TouchUp;
    input.handle(event);
    CHECK(!input.touches()[2].active && input.touch_released(2));
    input.end_frame();
    CHECK(!input.touch_released(2));
    return true;
}

bool test_application() {
    obsidian::Application application(320, 180);
    CHECK(application.initialize(320, 180));
    application.settings().render_distance = 2;
    application.activate(obsidian::ui::UiAction::AddServer);
    CHECK(application.ui_model().screen == obsidian::ui::Screen::AddServer);
    application.ui_model().focused_field = "server_port";
    application.ui_model().server_port_input.clear();
    obsidian::InputEvent text;
    text.type = obsidian::InputEventType::Text;
    text.text = "19";
    application.handle(text);
    application.tick(1.0f / 60.0f);
    CHECK(application.ui_model().server_port_input == "19");
    obsidian::InputEvent backspace;
    backspace.type = obsidian::InputEventType::KeyDown;
    backspace.key = obsidian::Key::Backspace;
    application.handle(backspace);
    application.tick(1.0f / 60.0f);
    CHECK(application.ui_model().server_port_input == "1");

    application.activate(obsidian::ui::UiAction::Play);
    CHECK(application.ui_model().screen == obsidian::ui::Screen::Play);
    application.activate(obsidian::ui::UiAction::CreateWorld);
    CHECK(application.ui_model().screen == obsidian::ui::Screen::CreateWorld);
    application.ui_model().world_name = "Test World";
    application.activate(obsidian::ui::UiAction::CreateWorld);
    CHECK(application.ui_model().screen == obsidian::ui::Screen::Game);
    CHECK(application.world().chunk_count() > 0);
    application.tick(1.0f / 60.0f);
    CHECK(application.world().chunk_count() > 0);
    application.activate(obsidian::ui::UiAction::None, "show_fps");
    CHECK(application.settings().show_fps);
    application.shutdown();
    return true;
}

#ifndef _WIN32
bool test_udp_negotiation() {
    const int server = ::socket(AF_INET, SOCK_DGRAM, 0);
    CHECK(server >= 0);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;
    CHECK(::bind(server, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0);
    socklen_t address_size = sizeof(address);
    CHECK(::getsockname(server, reinterpret_cast<sockaddr*>(&address), &address_size) == 0);
    timeval timeout{2, 0};
    ::setsockopt(server, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    obsidian::network::Client client;
    CHECK(client.connect("127.0.0.1", ntohs(address.sin_port)));
    client.update(1.0f);
    std::array<std::uint8_t, 2048> buffer{};
    sockaddr_in source{};
    socklen_t source_size = sizeof(source);
    auto count = ::recvfrom(server, buffer.data(), buffer.size(), 0,
                            reinterpret_cast<sockaddr*>(&source), &source_size);
    CHECK(count == 33 && buffer[0] == 0x01);
    const std::uint64_t ping_time = (static_cast<std::uint64_t>(buffer[1]) << 56) |
        (static_cast<std::uint64_t>(buffer[2]) << 48) | (static_cast<std::uint64_t>(buffer[3]) << 40) |
        (static_cast<std::uint64_t>(buffer[4]) << 32) | (static_cast<std::uint64_t>(buffer[5]) << 24) |
        (static_cast<std::uint64_t>(buffer[6]) << 16) | (static_cast<std::uint64_t>(buffer[7]) << 8) | buffer[8];
    std::vector<std::uint8_t> pong{0x1c};
    put_be64(pong, ping_time);
    put_be64(pong, 0x2122232425262728ULL);
    pong.insert(pong.end(), obsidian::protocol::kRakNetMagic.begin(), obsidian::protocol::kRakNetMagic.end());
    const std::string motd = "MCPE;Loopback;1;test;0;1;";
    put_be16(pong, static_cast<std::uint16_t>(motd.size()));
    pong.insert(pong.end(), motd.begin(), motd.end());
    CHECK(::sendto(server, pong.data(), pong.size(), 0, reinterpret_cast<sockaddr*>(&source), source_size) ==
          static_cast<ssize_t>(pong.size()));
    client.update(0.0f);
    CHECK(client.state() == obsidian::network::ConnectionState::Negotiating);

    count = ::recvfrom(server, buffer.data(), buffer.size(), 0,
                       reinterpret_cast<sockaddr*>(&source), &source_size);
    CHECK(count == 1372 && buffer[0] == 0x05 && buffer[17] == 11);
    std::vector<std::uint8_t> reply1{0x06};
    reply1.insert(reply1.end(), obsidian::protocol::kRakNetMagic.begin(), obsidian::protocol::kRakNetMagic.end());
    put_be64(reply1, 0x2122232425262728ULL);
    reply1.push_back(0);
    put_be16(reply1, 1400);
    CHECK(::sendto(server, reply1.data(), reply1.size(), 0, reinterpret_cast<sockaddr*>(&source), source_size) ==
          static_cast<ssize_t>(reply1.size()));
    client.update(0.0f);
    count = ::recvfrom(server, buffer.data(), buffer.size(), 0,
                       reinterpret_cast<sockaddr*>(&source), &source_size);
    CHECK(count == 34 && buffer[0] == 0x07);
    const std::array<std::uint8_t, 7> client_address{buffer[17], buffer[18], buffer[19], buffer[20],
                                                     buffer[21], buffer[22], buffer[23]};
    std::vector<std::uint8_t> reply2{0x08};
    reply2.insert(reply2.end(), obsidian::protocol::kRakNetMagic.begin(), obsidian::protocol::kRakNetMagic.end());
    put_be64(reply2, 0x2122232425262728ULL);
    reply2.insert(reply2.end(), client_address.begin(), client_address.end());
    put_be16(reply2, 1400);
    reply2.push_back(0);
    CHECK(::sendto(server, reply2.data(), reply2.size(), 0, reinterpret_cast<sockaddr*>(&source), source_size) ==
          static_cast<ssize_t>(reply2.size()));
    client.update(0.0f);
    CHECK(client.state() == obsidian::network::ConnectionState::AwaitingLogin);
    CHECK(client.server_name() == motd && client.stats().packets_sent >= 3 && client.stats().packets_received >= 3);
    client.disconnect();
    ::close(server);
    return true;
}
#endif

} // namespace

int main() {
    const std::vector<std::pair<const char*, bool (*)()>> tests{
        {"storage and terrain", test_storage_and_terrain},
        {"protocol", test_protocol},
        {"resources and settings", test_resources_and_settings},
        {"input", test_input},
        {"application", test_application},
#ifndef _WIN32
        {"UDP negotiation", test_udp_negotiation},
#endif
    };
    for (const auto& [name, test] : tests) {
        if (!test()) {
            std::cerr << "FAILED: " << name << '\n';
            return 1;
        }
        std::cout << "passed: " << name << '\n';
    }
    std::cout << "all core tests passed\n";
    return 0;
}
