// Obsidian - micro-benchmarks for core, world and render paths.
#include "core/Nbt.h"
#include "core/Crypto.h"
#include "net/BatchCodec.h"
#include "net/Packets.h"
#include "world/Chunk.h"
#include "render/Atlas.h"
#include "render/ShaderBytecode.h"
#include "core/Log.h"
#include "core/Math.h"

#include <chrono>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <functional>
#include <vector>

using clk = std::chrono::steady_clock;

static double ms(clk::time_point a, clk::time_point b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
}

static double bench(const char* name, int iters, const std::function<void()>& fn) {
    auto t0 = clk::now();
    for (int i = 0; i < iters; ++i) fn();
    auto t1 = clk::now();
    double total = ms(t0, t1);
    std::printf("%-34s %10.3f ms  (%.3f ms/iter, %d iters)\n", name, total, total / iters, iters);
    return total;
}

int main() {
    obsidian::Log::setLevel(obsidian::LogLevel::Warn);
    std::printf("Obsidian benchmarks\n----------------------\n");

    int iters = 200;

    // ---- Core: NBT serialize/parse ----
    {
        nlohmann::json doc = {{"name", "Obsidian"}, {"value", 42}, {"list", {1, 2, 3, 4, 5}}};
        auto serialized = obsidian::nbt::serialize(doc);
        bench("core::Nbt serialize", iters, [&] {
            auto out = obsidian::nbt::serialize(doc);
            (void)out;
        });
        bench("core::Nbt parse", iters, [&] {
            auto v = obsidian::nbt::parse(serialized);
            (void)v;
        });
    }

    // ---- Core: MD5 ----
    {
        const char* msg = "obsidian-benchmark-payload";
        bench("core::Crypto md5", iters * 10, [&] {
            uint8_t out[16];
            obsidian::crypto::md5(reinterpret_cast<const uint8_t*>(msg), std::strlen(msg), out);
            (void)out;
        });
    }

    // ---- Net: batch encode/decode ----
    {
        obsidian::net::BatchCodec codec;
        std::vector<std::vector<uint8_t>> packets;
        for (int i = 0; i < 4; ++i) {
            obsidian::Writer w;
            w.varu32(1); w.string("hello"); w.vari32(1337 + i);
            packets.push_back(w.data());
        }
        auto packed = codec.encode(packets);
        std::vector<std::vector<uint8_t>> out;
        bench("net::BatchCodec roundtrip", iters * 5, [&] {
            std::vector<std::vector<uint8_t>> o;
            codec.decode(packed, o);
            (void)o;
        });
    }

    // ---- Net: packet serialize/deserialize ----
    {
        obsidian::net::PlayerAuthInput p;
        p.pitch = 0.5f; p.yaw = 1.2f; p.position = {1, 70, 2};
        p.moveVector = {1, 0}; p.tick = 12345;
        bench("net::PlayerAuthInput roundtrip", iters, [&] {
            auto bytes = obsidian::net::serializePacket(p);
            auto pk = obsidian::net::deserializePacket(uint32_t(p.id()), bytes);
            (void)pk;
        });
    }

    // ---- Render: Atlas + shader bytecode ----
    {
        bench("render::Atlas construct", 5, [&] {
            obsidian::render::Atlas a;
            (void)a;
        });
        bench("render::ShaderBytecode size", 1000, [&] {
            volatile uint32_t s = obsidian::render::shader::chunk_vert_size +
                                  obsidian::render::shader::ui_frag_size;
            (void)s;
        });
    }

    // ---- Math: Mat4 ----
    {
        auto a = obsidian::Mat4::identity();
        auto b = obsidian::Mat4::identity();
        bench("core::Math Mat4 multiply", iters * 10, [&] {
            auto c = obsidian::Mat4::multiply(a, b);
            (void)c;
        });
    }

    std::printf("----------------------\ndone\n");
    return 0;
}
