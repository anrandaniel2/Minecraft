#pragma once
#include <array>
#include <span>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <optional>

namespace obsidian::crypto {

std::vector<uint8_t> randomBytes(size_t n);
void md5(const uint8_t* data, size_t len, uint8_t out[16]);
void sha256(const uint8_t* data, size_t len, uint8_t out[32]);
void sha384(const uint8_t* data, size_t len, uint8_t out[48]);
std::string base64Encode(std::span<const uint8_t> data);
inline std::string base64Encode(std::string_view s) {
    return base64Encode(std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(s.data()), s.size()));
}
std::vector<uint8_t> base64Decode(std::string_view s);
std::string base64UrlEncode(std::span<const uint8_t> data);
std::vector<uint8_t> base64UrlDecode(std::string_view s);

// AES-256-CTR stream (Bedrock uses IV = key[0..12] + 00 00 00 02).
class Aes256Ctr {
public:
    explicit Aes256Ctr(const uint8_t key[32], const uint8_t iv[16]);
    ~Aes256Ctr();
    Aes256Ctr(const Aes256Ctr&) = delete;
    Aes256Ctr& operator=(const Aes256Ctr&) = delete;
    void xorStream(uint8_t* data, size_t len);
private:
    struct Impl;
    Impl* impl_;
};

// P-256 ECDH + ECDSA (P-256 / P-384) via mbedTLS.
class EcKey {
public:
    EcKey();
    ~EcKey();
    EcKey(const EcKey&) = delete;
    EcKey& operator=(const EcKey&) = delete;
    bool generateP256();
    bool generateP384();
    bool parsePublicKeyDer(std::span<const uint8_t> der); // SubjectPublicKeyInfo
    bool parsePrivateKeyPem(std::string_view pem);
    std::vector<uint8_t> publicKeyDer() const;   // SubjectPublicKeyInfo
    std::vector<uint8_t> publicKeyPoint() const; // uncompressed EC point
    bool ecdhP256(const EcKey& peer, uint8_t shared[32]) const;
    bool ecdhP384(const EcKey& peer, uint8_t shared[48]) const;
    bool signP256(std::span<const uint8_t> hash32, std::vector<uint8_t>& outAsn1Der) const;
    bool signP384(std::span<const uint8_t> hash48, std::vector<uint8_t>& outAsn1Der) const;
private:
    struct Impl;
    Impl* impl_;
};

bool verifyEcdsaP256(std::span<const uint8_t> pubDer, std::span<const uint8_t> msgHash, std::span<const uint8_t> sigDer);
bool verifyEcdsaP384(std::span<const uint8_t> pubDer, std::span<const uint8_t> msgHash, std::span<const uint8_t> sigDer);

} // namespace obsidian::crypto
