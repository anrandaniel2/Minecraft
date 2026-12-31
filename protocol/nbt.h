#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace obsidian::nbt {

struct BlockEntry {
    std::string block_name;
    std::size_t bytes_consumed = 0;
    bool valid = false;
};

// Reads one root compound used by a persistent Bedrock block palette entry.
// The parser is bounded and does not retain the state compound.
BlockEntry read_block_entry(const std::uint8_t* bytes, std::size_t size);

} // namespace obsidian::nbt
