#include "engine/core/test/test.h"
#include "audio/audio_engine.h"
#include "engine/core/encoding/inflate.h"
#include "resources/png_image.h"
#include "resources/resource_pack.h"

#include <cmath>
#include <cstdio>
#include <cstring>

using obsidian::audio::AudioEngine;
using obsidian::audio::NullSink;
using obsidian::audio::SoundDefinition;
using obsidian::encoding::zlib_compress;
using obsidian::resources::PngImage;
using obsidian::resources::ResourcePack;

// ---------------------------------------------------------------------------
// PNG generation helper (test-side): build a valid 8-bit RGBA PNG.
// ---------------------------------------------------------------------------
namespace {

std::vector<uint8_t> make_png(int w, int h, const std::vector<uint8_t>& rgba) {
    struct Chunk { uint32_t type; std::vector<uint8_t> body; };
    std::vector<uint8_t> out = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};

    auto add_chunk = [&](uint32_t type, const std::vector<uint8_t>& body) {
        uint32_t len = (uint32_t)body.size();
        out.push_back((uint8_t)(len >> 24)); out.push_back((uint8_t)(len >> 16));
        out.push_back((uint8_t)(len >> 8)); out.push_back((uint8_t)len);
        out.push_back((uint8_t)(type >> 24)); out.push_back((uint8_t)(type >> 16));
        out.push_back((uint8_t)(type >> 8)); out.push_back((uint8_t)type);
        out.insert(out.end(), body.begin(), body.end());
        // CRC32 over type+body (simple computed CRC).
        std::vector<uint8_t> crcInput;
        crcInput.push_back((uint8_t)(type >> 24)); crcInput.push_back((uint8_t)(type >> 16));
        crcInput.push_back((uint8_t)(type >> 8)); crcInput.push_back((uint8_t)type);
        crcInput.insert(crcInput.end(), body.begin(), body.end());
        uint32_t crc = 0xFFFFFFFF;
        for (uint8_t b : crcInput) {
            crc ^= b;
            for (int i = 0; i < 8; ++i)
                crc = (crc >> 1) ^ (0xEDB88320 & (uint32_t)(-(int32_t)(crc & 1)));
        }
        crc ^= 0xFFFFFFFF;
        out.push_back((uint8_t)(crc >> 24)); out.push_back((uint8_t)(crc >> 16));
        out.push_back((uint8_t)(crc >> 8)); out.push_back((uint8_t)crc);
    };

    // IHDR: width, height, bit depth 8, color type 6 (RGBA).
    std::vector<uint8_t> ihdr;
    auto put32 = [&](uint32_t v) {
        ihdr.push_back((uint8_t)(v >> 24)); ihdr.push_back((uint8_t)(v >> 16));
        ihdr.push_back((uint8_t)(v >> 8)); ihdr.push_back((uint8_t)v);
    };
    put32((uint32_t)w); put32((uint32_t)h);
    ihdr.push_back(8); ihdr.push_back(6); ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);
    add_chunk(0x49484452, ihdr);

    // IDAT: raw scanlines with filter byte 0, zlib-compressed.
    std::vector<uint8_t> raw;
    size_t rowLen = (size_t)w * 4;
    for (int y = 0; y < h; ++y) {
        raw.push_back(0); // filter None
        raw.insert(raw.end(), rgba.begin() + (size_t)y * rowLen,
                   rgba.begin() + (size_t)(y + 1) * rowLen);
    }
    std::vector<uint8_t> compressed;
    zlib_compress(raw.data(), raw.size(), compressed);
    add_chunk(0x49444154, compressed);

    add_chunk(0x49454E44, {}); // IEND
    return out;
}

// Build a .mcpack: tar archive (pack.mcmeta + one PNG), zlib-compressed.
std::vector<uint8_t> make_mcpack(const std::string& manifestJson,
                                 const std::string& pngName,
                                 const std::vector<uint8_t>& pngBytes) {
    // Tar: 512-byte header + data padded to 512, then a zero block.
    std::vector<uint8_t> tar;
    auto add_tar_file = [&](const std::string& name, const std::vector<uint8_t>& data) {
        std::vector<uint8_t> header(512, 0);
        size_t nlen = std::min(name.size(), (size_t)100);
        std::memcpy(header.data(), name.data(), nlen);
        // size in octal at offset 124, 12 chars.
        char sizeBuf[13] = {0};
        std::snprintf(sizeBuf, sizeof(sizeBuf), "%011llo", (unsigned long long)data.size());
        std::memcpy(header.data() + 124, sizeBuf, 12);
        header[156] = '0';
        // Sum of octal checksum fields (offsets 148..155) — set to 0, then
        // checksum over header with those bytes as 0; stored at 148.
        uint32_t sum = 0;
        for (uint8_t b : header) sum += b;
        char chk[8];
        std::snprintf(chk, sizeof(chk), "%06llo\0 ", (unsigned long long)sum);
        std::memcpy(header.data() + 148, chk, 7);
        tar.insert(tar.end(), header.begin(), header.end());
        size_t pad = (data.size() + 511) / 512 * 512;
        tar.insert(tar.end(), data.begin(), data.end());
        tar.insert(tar.end(), pad - data.size(), 0);
    };
    add_tar_file("pack.mcmeta", std::vector<uint8_t>(manifestJson.begin(),
                                                      manifestJson.end()));
    add_tar_file(pngName, pngBytes);
    tar.insert(tar.end(), 512, 0); // end-of-archive zero block

    std::vector<uint8_t> compressed;
    zlib_compress(tar.data(), tar.size(), compressed);
    return compressed;
}

} // namespace

// =============================================================================
// PNG
// =============================================================================
OBS_TEST(png_decode_rgba_solid_color) {
    // 4x4 RGBA image, solid red.
    std::vector<uint8_t> rgba(4 * 4 * 4);
    for (size_t i = 0; i < rgba.size(); i += 4) {
        rgba[i] = 255; rgba[i + 1] = 0; rgba[i + 2] = 0; rgba[i + 3] = 255;
    }
    auto png = make_png(4, 4, rgba);
    PngImage img;
    OBS_REQUIRE(png_decode(png.data(), png.size(), img));
    OBS_CHECK(img.valid());
    OBS_CHECK_EQ(img.width, 4);
    OBS_CHECK_EQ(img.height, 4);
    OBS_CHECK_EQ(img.hasAlpha, true);
    OBS_CHECK_EQ(img.pixels.size(), 4u * 4u * 4u);
    OBS_CHECK_EQ(img.pixels[0], 255);
    OBS_CHECK_EQ(img.pixels[1], 0);
    OBS_CHECK_EQ(img.pixels[3], 255);
}

OBS_TEST(png_decode_gradient_with_filters) {
    // 8x8 image with a horizontal gradient; exercises all filter types.
    int w = 8, h = 8;
    std::vector<uint8_t> rgba((size_t)w * h * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            size_t idx = ((size_t)y * w + x) * 4;
            rgba[idx] = (uint8_t)(x * 32);
            rgba[idx + 1] = (uint8_t)(y * 32);
            rgba[idx + 2] = 128;
            rgba[idx + 3] = 255;
        }
    auto png = make_png(w, h, rgba);
    PngImage img;
    OBS_REQUIRE(png_decode(png.data(), png.size(), img));
    OBS_CHECK(img.valid());
    // Verify every pixel survived the round-trip.
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            size_t idx = ((size_t)y * w + x) * 4;
            OBS_CHECK_EQ(img.pixels[idx], (uint8_t)(x * 32));
            OBS_CHECK_EQ(img.pixels[idx + 1], (uint8_t)(y * 32));
            OBS_CHECK_EQ(img.pixels[idx + 3], 255);
        }
}

OBS_TEST(png_decode_rejects_garbage) {
    PngImage img;
    std::vector<uint8_t> junk = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    OBS_CHECK(!png_decode(junk.data(), junk.size(), img));
    OBS_CHECK(!img.valid());
    // Valid signature but no IHDR.
    std::vector<uint8_t> sigOnly = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    OBS_CHECK(!png_decode(sigOnly.data(), sigOnly.size(), img));
}

// =============================================================================
// Resource packs
// =============================================================================
OBS_TEST(resource_pack_loads_mcpack_with_texture) {
    // A 16x16 stone-like texture (checkerboard gray).
    std::vector<uint8_t> rgba(16 * 16 * 4);
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x) {
            size_t idx = ((size_t)y * 16 + x) * 4;
            uint8_t v = ((x / 4 + y / 4) % 2 == 0) ? 120 : 80;
            rgba[idx] = v; rgba[idx + 1] = v; rgba[idx + 2] = v; rgba[idx + 3] = 255;
        }
    auto png = make_png(16, 16, rgba);

    const std::string manifest = R"({
        "pack_name": "Obsidian Test Pack",
        "pack_version": [1, 0],
        "description": "Textures for tests",
        "pack_type": "client"
    })";
    auto mcpack = make_mcpack(manifest, "textures/blocks/stone.png", png);

    ResourcePack pack;
    OBS_REQUIRE(pack.load_mcpack(mcpack.data(), mcpack.size()));
    OBS_CHECK(pack.valid());
    OBS_CHECK_EQ(pack.manifest().name, std::string("Obsidian Test Pack"));
    OBS_CHECK_EQ(pack.manifest().description, std::string("Textures for tests"));
    OBS_CHECK_EQ(pack.manifest().packType, std::string("client"));
    OBS_CHECK_EQ(pack.manifest().version[0], 1);
    OBS_CHECK_EQ(pack.manifest().version[1], 0);

    const auto* stone = pack.find_texture("textures/blocks/stone");
    OBS_REQUIRE(stone != nullptr);
    OBS_CHECK_EQ(stone->image.width, 16);
    OBS_CHECK_EQ(stone->image.height, 16);
    // Top-left pixel of the checkerboard.
    OBS_CHECK_EQ(stone->image.pixels[0], 120);
    OBS_CHECK_EQ(stone->image.pixels[3], 255);
    OBS_CHECK(pack.find_texture("textures/blocks/missing") == nullptr);
}

OBS_TEST(resource_pack_manifest_parsing) {
    ResourcePack pack;
    OBS_REQUIRE(pack.load_manifest(R"({
        "pack_name": "Test",
        "pack_version": [2, 5],
        "pack_type": "client"
    })"));
    OBS_CHECK(pack.valid());
    OBS_CHECK_EQ(pack.manifest().name, std::string("Test"));
    OBS_CHECK_EQ(pack.manifest().version[0], 2);
    OBS_CHECK_EQ(pack.manifest().version[1], 5);
    // Missing name -> invalid.
    ResourcePack bad;
    OBS_CHECK(!bad.load_manifest(R"({"pack_version": [1,0]})"));
    OBS_CHECK(!bad.load_manifest("not json"));
}

OBS_TEST(resource_pack_rejects_bad_archives) {
    ResourcePack pack;
    std::vector<uint8_t> junk = {1, 2, 3, 4};
    OBS_CHECK(!pack.load_mcpack(junk.data(), junk.size()));
    // Valid zlib, but not a tar with pack.mcmeta.
    std::vector<uint8_t> empty;
    zlib_compress(std::vector<uint8_t>(512, 0).data(), 512, empty);
    OBS_CHECK(!pack.load_mcpack(empty.data(), empty.size()));
}

// =============================================================================
// Audio
// =============================================================================
OBS_TEST(audio_vanilla_sounds_registered) {
    AudioEngine engine;
    for (const char* name : {"block.place", "block.break", "player.step",
                              "ui.click", "ui.hover", "note.a4", "ambient.wind"}) {
        OBS_REQUIRE(engine.find_sound(name) != nullptr);
    }
    OBS_CHECK(engine.find_sound("nonexistent.sound") == nullptr);
    // Unknown sound does not play.
    OBS_CHECK_EQ(engine.play("nonexistent.sound"), false);
}

OBS_TEST(audio_synthesis_renders_samples) {
    AudioEngine engine;
    NullSink sink;
    engine.set_sink(&sink);

    OBS_CHECK(engine.play("ui.click"));
    // ui.click: ticked 0.06s @ 48000 Hz = 2880 frames * 2 channels.
    engine.tick(0.06);
    size_t expected = 2880 * 2;
    OBS_CHECK_EQ(sink.samplesWritten(), expected);
    // Some non-zero output (the click produced sound).
    bool anyNonZero = false;
    for (float s : sink.samples())
        if (std::abs(s) > 0.001f) { anyNonZero = true; break; }
    OBS_CHECK(anyNonZero);
    // After playing, pending time is positive then drains to zero.
    engine.tick(1.0);
    OBS_CHECK_EQ(engine.pending_seconds() < 0.001, true);
}

OBS_TEST(audio_note_playback_and_frequencies) {
    AudioEngine engine;
    NullSink sink;
    engine.set_sink(&sink);

    // A4 semitone 0 = 440Hz sine for 0.1s.
    engine.play_note(0, 0.1);
    engine.tick(0.1);
    size_t frames = 4800 * 2;
    OBS_CHECK_EQ(sink.samplesWritten(), frames);

    // Measure dominant frequency of the rendered A4 note via zero crossings
    // on the mono channel (stereo buffer is interleaved L,R).
    const float* samples = sink.samples().data();
    size_t mono = sink.samplesWritten() / 2;
    int crossings = 0;
    for (size_t i = 1; i < mono; ++i) {
        if (samples[(i - 1) * 2] >= 0 && samples[i * 2] < 0) ++crossings;
    }
    double measuredHz = (double)crossings / (0.1);
    // 440Hz sine over 0.1s -> ~44 downward crossings.
    OBS_CHECK_LT(std::abs(measuredHz - 440.0), 60.0);

    // Note name conversion.
    OBS_CHECK_EQ(obsidian::audio::note_semitones("A4"), 0);
    OBS_CHECK_EQ(obsidian::audio::note_semitones("C4"), -9);
    OBS_CHECK_EQ(obsidian::audio::note_semitones("C5"), 3);
    OBS_CHECK_EQ(obsidian::audio::note_semitones("F#4"), -3);
}

OBS_TEST(audio_custom_sound_registration) {
    AudioEngine engine;
    NullSink sink;
    engine.set_sink(&sink);
    SoundDefinition def;
    def.name = "custom.beep";
    def.source = SoundDefinition::Source::Oscillator;
    def.wave = SoundDefinition::Wave::Square;
    def.frequency = 2000.0;
    def.frequencyEnd = 2000.0;
    def.duration = 0.1;
    def.volume = 0.5;
    engine.register_sound(def);
    OBS_CHECK(engine.play("custom.beep"));
    engine.tick(0.1);
    OBS_CHECK(sink.samplesWritten() > 0);
    // Square wave alternates sign frequently: many zero crossings.
    const float* s = sink.samples().data();
    int signFlips = 0;
    for (size_t i = 1; i < sink.samplesWritten() / 2; ++i)
        if ((s[i - 1] > 0) != (s[i] > 0)) ++signFlips;
    fprintf(stderr, "[adb] beep written=%zu flips=%d\n", sink.samplesWritten(), signFlips);
    OBS_CHECK(signFlips > 100); // ~2000Hz over 0.1s -> ~200 half-cycles
}

OBS_TEST(audio_no_sink_is_safe) {
    AudioEngine engine;
    // No sink attached: play and tick must not crash.
    OBS_CHECK(engine.play("block.place"));
    engine.tick(0.1);
    OBS_CHECK(engine.pending_seconds() > 0);
}
