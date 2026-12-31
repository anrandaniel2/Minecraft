#pragma once
#include <cstdint>
#include <vector>
#include <span>

namespace obsidian::zip {
// zlib-wrapped (RFC1950) streams
bool inflate(std::span<const uint8_t> src, std::vector<uint8_t>& out, size_t maxOut = 64 * 1024 * 1024);
bool deflate(std::span<const uint8_t> src, std::vector<uint8_t>& out, int level = 6);
// raw DEFLATE (RFC1951) streams — used by Bedrock compression algorithm 0
bool rawInflate(std::span<const uint8_t> src, std::vector<uint8_t>& out, size_t maxOut = 64 * 1024 * 1024);
bool rawDeflate(std::span<const uint8_t> src, std::vector<uint8_t>& out, int level = 6);
// Snappy / S2 block decompression — used by Bedrock compression algorithm 1
bool snappyInflate(std::span<const uint8_t> src, std::vector<uint8_t>& out, size_t maxOut = 64 * 1024 * 1024);
} // namespace obsidian::zip
