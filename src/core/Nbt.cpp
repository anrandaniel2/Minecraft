#include "core/Nbt.h"
#include "core/Buffer.h"

#include <cstring>

namespace obsidian::nbt {
namespace {

enum Tag : uint8_t {
    End = 0, Byte = 1, Short = 2, Int = 3, Long = 4, Float = 5, Double = 6,
    ByteArray = 7, String = 8, List = 9, Compound = 10, IntArray = 11, LongArray = 12
};

class NbtReader {
public:
    explicit NbtReader(Reader& r) : r_(r) {}
    Value root() {
        uint8_t t = r_.u8();
        std::string name = r_.string(); // varuint32 length
        (void)name;
        if (t == End) return Value::object();
        return readPayload(t, 0);
    }
private:
    Value readPayload(uint8_t t, int depth) {
        if (depth > 64) throw BufferError("NBT depth exceeded");
        switch (t) {
        case Byte: return static_cast<int8_t>(r_.u8());
        case Short: return r_.i16le();
        case Int: return zigzag32(r_.varu32());
        case Long: {
            uint64_t z = r_.varu64();
            uint64_t v = (z >> 1) ^ (~(z & 1) + 1);
            return static_cast<int64_t>(v);
        }
        case Float: return r_.f32le();
        case Double: return r_.f64le();
        case ByteArray: {
            uint32_t n = r_.varu32();
            auto b = r_.fixedBytes(n);
            Value arr = Value::array();
            for (auto x : b) arr.push_back(static_cast<int8_t>(x));
            return arr;
        }
        case String: return r_.string();
        case List: {
            uint8_t et = r_.u8();
            uint32_t n = r_.varu32();
            if (n > 1'000'000) throw BufferError("NBT list too large");
            Value arr = Value::array();
            for (uint32_t i = 0; i < n; ++i) arr.push_back(readPayload(et == End ? Byte : et, depth + 1));
            return arr;
        }
        case Compound: {
            Value obj = Value::object();
            for (;;) {
                uint8_t ct = r_.u8();
                if (ct == End) break;
                std::string key = r_.string();
                obj[key] = readPayload(ct, depth + 1);
            }
            return obj;
        }
        case IntArray: {
            uint32_t n = r_.varu32();
            if (n > 1'000'000) throw BufferError("NBT int array too large");
            Value arr = Value::array();
            for (uint32_t i = 0; i < n; ++i) arr.push_back(zigzag32(r_.varu32()));
            return arr;
        }
        case LongArray: {
            uint32_t n = r_.varu32();
            if (n > 1'000'000) throw BufferError("NBT long array too large");
            Value arr = Value::array();
            for (uint32_t i = 0; i < n; ++i) arr.push_back(zigzag64(r_.varu64()));
            return arr;
        }
        default: throw BufferError("unknown NBT tag " + std::to_string(t));
        }
    }
    static int32_t zigzag32(uint32_t z) { return static_cast<int32_t>((z >> 1) ^ (~(z & 1) + 1)); }
    static int64_t zigzag64(uint64_t z) { return static_cast<int64_t>((z >> 1) ^ (~(z & 1) + 1)); }
    static uint32_t unzigzag32(int32_t v) { return (static_cast<uint32_t>(v) << 1) ^ static_cast<uint32_t>(v >> 31); }
    static uint64_t unzigzag64(int64_t v) { return (static_cast<uint64_t>(v) << 1) ^ static_cast<uint64_t>(v >> 63); }
    Reader& r_;
public:
    static uint32_t encodeZigzag32(int32_t v) { return unzigzag32(v); }
    static uint64_t encodeZigzag64(int64_t v) { return unzigzag64(v); }
};

uint8_t tagOf(const Value& v) {
    if (v.is_boolean() || v.is_number_integer()) return Byte;
    if (v.is_number_unsigned()) return Int;
    if (v.is_number_float()) return Double;
    if (v.is_string()) return String;
    if (v.is_object()) return Compound;
    if (v.is_array()) return List;
    return Byte;
}

void writePayload(Writer& w, uint8_t t, const Value& v) {
    switch (t) {
    case Byte: w.i8(static_cast<int8_t>(v.get<int>())); break;
    case Short: w.i16le(static_cast<int16_t>(v.get<int>())); break;
    case Int: w.varu32(NbtReader::encodeZigzag32(v.get<int32_t>())); break;
    case Long: w.varu64(NbtReader::encodeZigzag64(v.get<int64_t>())); break;
    case Float: w.f32le(v.get<float>()); break;
    case Double: w.f64le(v.get<double>()); break;
    case ByteArray: {
        w.varu32(static_cast<uint32_t>(v.size()));
        for (auto& e : v) w.i8(static_cast<int8_t>(e.get<int>()));
        break;
    }
    case String: w.string(v.get<std::string>()); break;
    case List: {
        uint8_t et = v.empty() ? End : tagOf(v[0]);
        w.u8(et);
        w.varu32(static_cast<uint32_t>(v.size()));
        for (auto& e : v) writePayload(w, et, e);
        break;
    }
    case Compound:
        for (auto it = v.begin(); it != v.end(); ++it) {
            uint8_t ct = tagOf(it.value());
            w.u8(ct);
            w.string(it.key());
            writePayload(w, ct, it.value());
        }
        w.u8(End);
        break;
    case IntArray:
        w.varu32(static_cast<uint32_t>(v.size()));
        for (auto& e : v) w.varu32(NbtReader::encodeZigzag32(e.get<int32_t>()));
        break;
    case LongArray:
        w.varu32(static_cast<uint32_t>(v.size()));
        for (auto& e : v) w.varu64(NbtReader::encodeZigzag64(e.get<int64_t>()));
        break;
    default: throw BufferError("unsupported NBT write tag");
    }
}

} // namespace

Value parse(std::span<const uint8_t> data, size_t* consumed) {
    Reader r(data);
    Value v = NbtReader(r).root();
    if (consumed) *consumed = r.pos();
    return v;
}

std::vector<uint8_t> serialize(const Value& root) {
    Writer w;
    w.u8(Compound);
    w.string("");
    writePayload(w, Compound, root);
    return w.take();
}

} // namespace obsidian::nbt
