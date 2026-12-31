#pragma once
#include "core/Crypto.h"
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace obsidian::net {

struct LoginIdentity {
    std::string displayName = "Obsidian";
    std::string uuid = "";       // offline self-signed UUID (generated if empty)
    std::string deviceId = "";
    std::string languageCode = "en_US";
    int deviceOs = 1;            // Android (gophertunnel protocol.DeviceAndroid)
    std::string serverAddress;
    bool xboxAuthenticated = false; // false = offline / self-signed chain
};

// Exact Bedrock offline self-signed identity UUID v3:
// MD5(LE int64 ClientRandomId || DeviceId bytes), 8-byte words reversed, v3/variant bits set.
std::string deriveSelfSignedId(int64_t clientRandomId, std::string_view deviceId);

std::string makeJwt(const crypto::EcKey& key, const nlohmann::json& payload, const nlohmann::json& extraHeader = nullptr);
bool parseJwt(const std::string& token, nlohmann::json& header, nlohmann::json& payload,
              std::vector<uint8_t>& signature, std::string& signingInput);

// Constructs the Login.ConnectionRequest bytes (offline self-signed identity).
std::vector<uint8_t> makeLoginRequest(const LoginIdentity& identity, const crypto::EcKey& key,
                                      int64_t clientRandomId, std::string* outSelfSignedId = nullptr);

// Parses ServerToClientHandshake JWT, verifies ES384 signature against x5u key,
// performs ECDH with our private key, and derives SHA256(salt || sharedSecret).
bool processServerHandshake(const std::string& jwt, const crypto::EcKey& clientKey,
                            uint8_t outKey[32], std::string* error = nullptr);

} // namespace obsidian::net
