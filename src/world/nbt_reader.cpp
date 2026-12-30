#include "nbt_reader.hpp"

#include <cstring>

namespace obsidian {
namespace {

struct Cursor {
    const uint8_t* data;
    size_t size;
    size_t pos = 0;
    bool truncated = false;
    uint8_t u8() {
        if (pos >= size) { truncated = true; return 0; }
        return data[pos++];
    }
    uint16_t u16be() {
        uint16_t hi = u8(), lo = u8();
        return static_cast<uint16_t>((hi << 8) | lo);
    }
    uint32_t u32be() {
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) v = (v << 8) | u8();
        return v;
    }
    uint64_t u64be() {
        uint64_t v = 0;
        for (int i = 0; i < 8; ++i) v = (v << 8) | u8();
        return v;
    }
    bool skip(size_t n) {
        if (pos + n > size) { pos = size; truncated = true; return false; }
        pos += n;
        return true;
    }
    size_t remaining() const { return size - pos; }
};

constexpr int kMaxDepth = 32;
constexpr size_t kMaxCollection = 1u << 20;

bool read_payload(Cursor& c, uint8_t tag, NbtValue& out, int depth);

bool read_string(Cursor& c, std::string& out) {
    uint16_t len = c.u16be();
    if (c.pos + len > c.size) { c.pos = c.size; c.truncated = true; return false; }
    out.assign(reinterpret_cast<const char*>(c.data + c.pos), len);
    c.pos += len;
    return true;
}

bool read_payload(Cursor& c, uint8_t tag, NbtValue& out, int depth) {
    if (depth > kMaxDepth) { c.truncated = true; return false; }
    out = NbtValue{};
    switch (tag) {
        case 1: out.type = NbtValue::Type::Byte; out.integer = static_cast<int8_t>(c.u8()); out.boolean = out.integer != 0; return true;
        case 2: out.type = NbtValue::Type::Short; out.integer = static_cast<int16_t>(c.u16be()); return true;
        case 3: out.type = NbtValue::Type::Int; out.integer = static_cast<int32_t>(c.u32be()); return true;
        case 4: out.type = NbtValue::Type::Long; out.integer = static_cast<int64_t>(c.u64be()); return true;
        case 5: { out.type = NbtValue::Type::Float; uint32_t bits = c.u32be(); float f; std::memcpy(&f, &bits, 4); out.floating = f; return true; }
        case 6: { out.type = NbtValue::Type::Double; uint64_t bits = c.u64be(); double d; std::memcpy(&d, &bits, 8); out.floating = d; return true; }
        case 7: {
            out.type = NbtValue::Type::ByteArray;
            int32_t len = static_cast<int32_t>(c.u32be());
            if (len < 0 || static_cast<size_t>(len) > kMaxCollection) return false;
            if (!c.skip(static_cast<size_t>(len))) return false;
            out.bytes.assign(c.data + c.pos - static_cast<size_t>(len),
                             c.data + c.pos);
            return true;
        }
        case 8: out.type = NbtValue::Type::String; return read_string(c, out.str);
        case 9: {
            out.type = NbtValue::Type::List;
            uint8_t elem = c.u8();
            int32_t len = static_cast<int32_t>(c.u32be());
            out.list_element_type = elem;
            if (len < 0 || static_cast<size_t>(len) > kMaxCollection) return false;
            if (elem == 0) return len == 0;
            out.list.reserve(static_cast<size_t>(len));
            for (int32_t i = 0; i < len; ++i) {
                NbtValue item;
                if (!read_payload(c, elem, item, depth + 1)) return false;
                out.list.push_back(std::move(item));
            }
            return true;
        }
        case 10: {
            out.type = NbtValue::Type::Compound;
            while (true) {
                uint8_t child_tag = c.u8();
                if (c.truncated) return false;
                if (child_tag == 0) return true;
                std::string name;
                if (!read_string(c, name)) return false;
                NbtValue child;
                if (!read_payload(c, child_tag, child, depth + 1)) return false;
                out.compound.emplace(std::move(name), std::move(child));
            }
        }
        case 11: {
            out.type = NbtValue::Type::IntArray;
            int32_t len = static_cast<int32_t>(c.u32be());
            if (len < 0 || static_cast<size_t>(len) > kMaxCollection) return false;
            out.numbers.reserve(static_cast<size_t>(len));
            for (int32_t i = 0; i < len; ++i) out.numbers.push_back(static_cast<int32_t>(c.u32be()));
            return !c.truncated;
        }
        case 12: {
            out.type = NbtValue::Type::LongArray;
            int32_t len = static_cast<int32_t>(c.u32be());
            if (len < 0 || static_cast<size_t>(len) > kMaxCollection) return false;
            if (!c.skip(static_cast<size_t>(len) * 8)) return false;
            return true;
        }
        default: return false;
    }
}

} // namespace

NbtParseResult parse_nbt_root(const uint8_t* data, size_t size) {
    NbtParseResult result;
    if (!data || size == 0) { result.consumed = 0; return result; }
    Cursor cursor{data, size, 0, false};
    uint8_t tag = cursor.u8();
    if (tag != 10) {
        // Not a compound root: consume just the tag byte so following
        // layers can still align, as the reference lenient reader does.
        result.consumed = 1;
        return result;
    }
    std::string root_name;
    if (!read_string(cursor, root_name)) {
        result.consumed = size;
        return result;
    }
    NbtValue value;
    bool ok = read_payload(cursor, 10, value, 0);
    if (ok && !cursor.truncated) {
        result.value = std::move(value);
        result.consumed = cursor.pos;
        result.ok = true;
    } else {
        // Truncation consumes the rest; a complete-but-invalid payload
        // (bad tag inside) reports the cursor position reached.
        result.consumed = cursor.truncated ? size : cursor.pos;
        if (result.consumed == 0) result.consumed = size;
    }
    return result;
}

} // namespace obsidian
