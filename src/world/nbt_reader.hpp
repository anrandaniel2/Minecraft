#pragma once
// Minimal NBT reader sufficient for persistent palette entries and block
// entities: parses a full taggedvalue tree with bounds/depth checks.
// Malformed roots report how many bytes a lenient reader would consume
// (a structurally complete but invalid root consumes its own bytes; a
// truncated root consumes the rest of the buffer), matching the
// reference decoder's boundary behaviour.
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace obsidian {

struct NbtValue {
    enum class Type : uint8_t { End, Byte, Short, Int, Long, Float, Double, ByteArray,
                                String, List, Compound, IntArray, LongArray };
    Type type = Type::End;
    int64_t integer = 0;
    double floating = 0.0;
    bool boolean = false;
    std::string str;
    std::vector<uint8_t> bytes;
    std::vector<NbtValue> list;
    std::map<std::string, NbtValue> compound;
    std::vector<int64_t> numbers;
    uint8_t list_element_type = 0;

    const NbtValue* find(const std::string& key) const {
        auto it = compound.find(key);
        return it == compound.end() ? nullptr : &it->second;
    }
};

struct NbtParseResult {
    std::optional<NbtValue> value; // root compound when valid
    size_t consumed = 0;
    bool ok = false;
};

// Parses one root tag from `data`. Never throws; see header comment for the
// consumed-bytes contract on failure.
NbtParseResult parse_nbt_root(const uint8_t* data, size_t size);

} // namespace obsidian
