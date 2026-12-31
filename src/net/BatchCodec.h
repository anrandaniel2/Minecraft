#pragma once
#include "core/Crypto.h"
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace obsidian::net {

// Bedrock packet batch framing + AES-256-CTR encryption (protocol 2259).
class BatchCodec {
public:
    bool compress = true;
    int compressionThreshold = 256;

    void enableEncryption(const uint8_t key[32]);
    bool encrypted() const { return bool(encipher_); }

    std::vector<uint8_t> encode(const std::vector<std::vector<uint8_t>>& packets);
    bool decode(const std::vector<uint8_t>& raw, std::vector<std::vector<uint8_t>>& packets, std::string* error = nullptr);

private:
    struct CipherState {
        std::unique_ptr<crypto::Aes256Ctr> ctr;
        uint64_t counter = 0;
        std::array<uint8_t, 32> key{};
    };
    std::unique_ptr<CipherState> encipher_;
    std::unique_ptr<CipherState> decipher_;
    std::array<uint8_t, 32> key_{};
};

} // namespace obsidian::net
