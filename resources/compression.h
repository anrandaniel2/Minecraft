#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace obsidian::resources {

bool inflate_raw(const std::vector<std::uint8_t>& input, std::vector<std::uint8_t>& output,
                 std::size_t expected_size, std::string* error = nullptr);
bool inflate_zlib(const std::vector<std::uint8_t>& input, std::vector<std::uint8_t>& output,
                  std::size_t expected_size, std::string* error = nullptr);
std::uint32_t crc32(const std::uint8_t* bytes, std::size_t size);

} // namespace obsidian::resources
