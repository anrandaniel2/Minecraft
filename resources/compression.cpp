#include "resources/compression.h"

#include <algorithm>
#include <dlfcn.h>
#include <cstring>

namespace obsidian::resources {
namespace {

using Byte = unsigned char;
using UInt = unsigned int;
using ULong = unsigned long;
using VoidPointer = void*;
using AllocFunction = VoidPointer (*)(VoidPointer, UInt, UInt);
using FreeFunction = void (*)(VoidPointer, VoidPointer);

struct ZStream {
    Byte* next_in;
    UInt avail_in;
    ULong total_in;
    Byte* next_out;
    UInt avail_out;
    ULong total_out;
    char* msg;
    void* state;
    AllocFunction alloc;
    FreeFunction free;
    VoidPointer opaque;
    int data_type;
    ULong adler;
    ULong reserved;
};

struct ZlibApi {
    void* library = nullptr;
    const char* (*version)() = nullptr;
    int (*init2)(ZStream*, int, const char*, int) = nullptr;
    int (*init)(ZStream*, const char*, int) = nullptr;
    int (*inflate)(ZStream*, int) = nullptr;
    int (*end)(ZStream*) = nullptr;
    bool failed = false;

    bool load() {
        if (library || failed) return library != nullptr;
        library = dlopen("libz.so.1", RTLD_LAZY | RTLD_LOCAL);
        if (!library) library = dlopen("libz.so", RTLD_LAZY | RTLD_LOCAL);
        if (!library) { failed = true; return false; }
        version = reinterpret_cast<const char* (*)()>(dlsym(library, "zlibVersion"));
        init2 = reinterpret_cast<int (*)(ZStream*, int, const char*, int)>(dlsym(library, "inflateInit2_"));
        init = reinterpret_cast<int (*)(ZStream*, const char*, int)>(dlsym(library, "inflateInit_"));
        inflate = reinterpret_cast<int (*)(ZStream*, int)>(dlsym(library, "inflate"));
        end = reinterpret_cast<int (*)(ZStream*)>(dlsym(library, "inflateEnd"));
        if (!version || !init2 || !init || !inflate || !end) { failed = true; return false; }
        return true;
    }
};

ZlibApi& api() {
    static ZlibApi value;
    return value;
}

bool inflate_impl(const std::vector<std::uint8_t>& input, std::vector<std::uint8_t>& output,
                  std::size_t expected_size, int window_bits, std::string* error) {
    output.clear();
    if (input.empty() || input.size() > 64 * 1024 * 1024 || expected_size > 256 * 1024 * 1024) {
        if (error) *error = "compression input or output limit exceeded";
        return false;
    }
    auto& z = api();
    if (!z.load()) {
        if (error) *error = "platform zlib is unavailable";
        return false;
    }
    ZStream stream{};
    stream.next_in = const_cast<Byte*>(input.data());
    stream.avail_in = static_cast<UInt>(input.size());
    const int initialized = window_bits < 0 ? z.init2(&stream, window_bits, z.version(), sizeof(stream))
                                             : z.init(&stream, z.version(), sizeof(stream));
    if (initialized != 0) {
        if (error) *error = "zlib initialization failed";
        return false;
    }
    output.resize(expected_size ? expected_size : 4096);
    int status = 0;
    for (;;) {
        if (stream.total_out == output.size()) output.resize(output.size() + 4096);
        stream.next_out = output.data() + stream.total_out;
        stream.avail_out = static_cast<UInt>(output.size() - stream.total_out);
        status = z.inflate(&stream, 0);
        if (status == 1) break; // Z_STREAM_END
        if (status != 0 && status != -5) { // Z_OK or Z_BUF_ERROR may be retried
            z.end(&stream);
            output.clear();
            if (error) *error = "invalid compressed data";
            return false;
        }
        if (stream.avail_in == 0 && stream.avail_out != 0 && status == -5) {
            z.end(&stream);
            output.clear();
            if (error) *error = "truncated compressed data";
            return false;
        }
        if (output.size() > 256 * 1024 * 1024) {
            z.end(&stream);
            output.clear();
            if (error) *error = "decompressed size limit exceeded";
            return false;
        }
    }
    output.resize(stream.total_out);
    z.end(&stream);
    return true;
}

} // namespace

bool inflate_raw(const std::vector<std::uint8_t>& input, std::vector<std::uint8_t>& output,
                 std::size_t expected_size, std::string* error) {
    return inflate_impl(input, output, expected_size, -15, error);
}

bool inflate_zlib(const std::vector<std::uint8_t>& input, std::vector<std::uint8_t>& output,
                  std::size_t expected_size, std::string* error) {
    return inflate_impl(input, output, expected_size, 15, error);
}

std::uint32_t crc32(const std::uint8_t* bytes, std::size_t size) {
    std::uint32_t crc = 0xffffffffu;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= bytes[i];
        for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

} // namespace obsidian::resources
