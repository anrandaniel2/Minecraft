#pragma once
#include <nlohmann/json.hpp>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace obsidian::nbt {
using Value = nlohmann::json;

// Bedrock NetworkLittleEndian NBT: zigzag varint for int32/int64, u16le for
// int16, varuint32 string lengths, fixed LE floats/doubles.
Value parse(std::span<const uint8_t> data, size_t* consumed = nullptr);
std::vector<uint8_t> serialize(const Value& root);
} // namespace obsidian::nbt
