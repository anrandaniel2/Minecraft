// =============================================================================
// OBSIDIAN - Native DEFLATE / zlib decompression (RFC 1951 & RFC 1950)
// -----------------------------------------------------------------------------
// Bedrock chunk blobs, NBT payloads, and resource-pack archives are zlib/deflate
// compressed. Implemented directly in C++ with no external compression library.
// =============================================================================
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace obsidian::encoding {

// Decompress a raw DEFLATE stream (RFC 1951). Returns false on malformed data
// or when the output exceeds maxOutput (0 = unlimited, capped at 256 MiB).
bool inflate_raw(const uint8_t* data, size_t size, std::vector<uint8_t>& out,
                 size_t maxOutput = 0);

// Decompress a zlib stream (RFC 1950: 2-byte header + DEFLATE + Adler-32).
bool zlib_decompress(const uint8_t* data, size_t size, std::vector<uint8_t>& out,
                     size_t maxOutput = 0);

// Compute Adler-32 (used for zlib stream verification).
uint32_t adler32(const uint8_t* data, size_t size);

// Compress a zlib stream (RFC 1950) using stored (uncompressed) DEFLATE
// blocks: always-valid output, O(n) time. Used for protocol-level compression
// where bandwidth optimization is secondary to correctness.
bool zlib_compress(const uint8_t* data, size_t size, std::vector<uint8_t>& out);

} // namespace obsidian::encoding
