#include "core/Crypto.h"
#include "mbedtls/aes.h"
#include "mbedtls/asn1.h"
#include "mbedtls/base64.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/ecdh.h"
#include "mbedtls/ecdsa.h"
#include "mbedtls/ecp.h"
#include "mbedtls/entropy.h"
#include "mbedtls/error.h"
#include "mbedtls/pk.h"
#include "mbedtls/md5.h"
#include "mbedtls/sha256.h"
#include "mbedtls/sha512.h"
#include <cstring>
#include <stdexcept>

namespace obsidian::crypto {

std::vector<uint8_t> randomBytes(size_t n) {
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context drbg;
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&drbg);
    std::vector<uint8_t> out(n);
    int rc = mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, nullptr, 0);
    if (rc == 0) rc = mbedtls_ctr_drbg_random(&drbg, out.data(), out.size());
    mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&entropy);
    if (rc != 0) throw std::runtime_error("RNG failed: " + std::to_string(rc));
    return out;
}

void md5(const uint8_t* data, size_t len, uint8_t out[16]) {
    mbedtls_md5(data, len, out);
}
void sha256(const uint8_t* data, size_t len, uint8_t out[32]) {
    mbedtls_sha256(data, len, out, 0);
}
void sha384(const uint8_t* data, size_t len, uint8_t out[48]) {
    mbedtls_sha512(data, len, out, 1);
}

std::string base64Encode(std::span<const uint8_t> data) {
    size_t olen = 0;
    int rc = mbedtls_base64_encode(nullptr, 0, &olen, data.data(), data.size());
    if (rc != MBEDTLS_ERR_BASE64_BUFFER_TOO_SMALL && rc != 0) return {};
    std::vector<unsigned char> tmp(olen + 1);
    rc = mbedtls_base64_encode(tmp.data(), tmp.size(), &olen, data.data(), data.size());
    if (rc != 0) return {};
    return std::string(reinterpret_cast<const char*>(tmp.data()), olen);
}
std::vector<uint8_t> base64Decode(std::string_view s) {
    size_t olen = 0;
    int rc = mbedtls_base64_decode(nullptr, 0, &olen, reinterpret_cast<const unsigned char*>(s.data()), s.size());
    if (rc != MBEDTLS_ERR_BASE64_BUFFER_TOO_SMALL && rc != 0) return {};
    std::vector<uint8_t> out(olen + 1);
    rc = mbedtls_base64_decode(out.data(), out.size(), &olen, reinterpret_cast<const unsigned char*>(s.data()), s.size());
    if (rc != 0) return {};
    out.resize(olen);
    return out;
}
std::string base64UrlEncode(std::span<const uint8_t> data) {
    auto s = base64Encode(data);
    for (char& c : s) { if (c == '+') c = '-'; else if (c == '/') c = '_'; }
    while (!s.empty() && s.back() == '=') s.pop_back();
    return s;
}
std::vector<uint8_t> base64UrlDecode(std::string_view s) {
    std::string t(s);
    for (char& c : t) { if (c == '-') c = '+'; else if (c == '_') c = '/'; }
    while (t.size() % 4) t.push_back('=');
    return base64Decode(t);
}

struct Aes256Ctr::Impl {
    mbedtls_aes_context ctx{};
    uint8_t stream[16]{};
    size_t offset = 16;
};

Aes256Ctr::Aes256Ctr(const uint8_t key[32], const uint8_t iv[16]) : impl_(new Impl) {
    mbedtls_aes_init(&impl_->ctx);
    mbedtls_aes_setkey_enc(&impl_->ctx, key, 256);
    std::memcpy(impl_->stream, iv, 16);
    impl_->offset = 16;
}
Aes256Ctr::~Aes256Ctr() {
    mbedtls_aes_free(&impl_->ctx);
    delete impl_;
}
void Aes256Ctr::xorStream(uint8_t* data, size_t len) {
    size_t i = 0;
    while (i < len) {
        if (impl_->offset == 16) {
            mbedtls_aes_crypt_ecb(&impl_->ctx, MBEDTLS_AES_ENCRYPT, impl_->stream, impl_->stream);
            impl_->offset = 0;
        }
        size_t n = std::min(len - i, 16 - impl_->offset);
        for (size_t j = 0; j < n; ++j) data[i + j] ^= impl_->stream[impl_->offset + j];
        impl_->offset += n;
        i += n;
    }
}

struct EcKey::Impl {
    mbedtls_ecp_keypair key{};
    bool initialized = false;
    Impl() { mbedtls_ecp_keypair_init(&key); initialized = true; }
    ~Impl() { if (initialized) mbedtls_ecp_keypair_free(&key); }
};

EcKey::EcKey() : impl_(new Impl) {}
EcKey::~EcKey() { delete impl_; }

static bool generateCurve(mbedtls_ecp_keypair* key, mbedtls_ecp_group_id curve) {
    mbedtls_ctr_drbg_context drbg;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_init(&drbg);
    mbedtls_entropy_init(&entropy);
    int rc = mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, nullptr, 0);
    if (rc == 0) rc = mbedtls_ecp_gen_key(curve, key, mbedtls_ctr_drbg_random, &drbg);
    mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&entropy);
    return rc == 0;
}

bool EcKey::generateP256() { return generateCurve(&impl_->key, MBEDTLS_ECP_DP_SECP256R1); }
bool EcKey::generateP384() { return generateCurve(&impl_->key, MBEDTLS_ECP_DP_SECP384R1); }



bool EcKey::parsePublicKeyDer(std::span<const uint8_t> der) {
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    int rc = mbedtls_pk_parse_public_key(&pk, der.data(), der.size());
    if (rc == 0 && mbedtls_pk_get_type(&pk) == MBEDTLS_PK_ECKEY) {
        mbedtls_ecp_keypair* src = mbedtls_pk_ec(pk);
        rc = mbedtls_ecp_group_copy(&impl_->key.grp, &src->grp);
        if (rc == 0) rc = mbedtls_mpi_copy(&impl_->key.Q.X, &src->Q.X);
        if (rc == 0) rc = mbedtls_mpi_copy(&impl_->key.Q.Y, &src->Q.Y);
        if (rc == 0) rc = mbedtls_mpi_copy(&impl_->key.Q.Z, &src->Q.Z);
    } else if (rc == 0) rc = -1;
    mbedtls_pk_free(&pk);
    return rc == 0;
}

bool EcKey::parsePrivateKeyPem(std::string_view pem) {
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    mbedtls_ctr_drbg_context drbg;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_init(&drbg);
    mbedtls_entropy_init(&entropy);
    int rc = mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, nullptr, 0);
    if (rc == 0) rc = mbedtls_pk_parse_key(&pk, reinterpret_cast<const unsigned char*>(pem.data()), pem.size() + 1,
                                           nullptr, 0, mbedtls_ctr_drbg_random, &drbg);
    if (rc == 0 && mbedtls_pk_get_type(&pk) == MBEDTLS_PK_ECKEY) {
        mbedtls_ecp_keypair* src = mbedtls_pk_ec(pk);
        rc = mbedtls_ecp_group_copy(&impl_->key.grp, &src->grp);
        if (rc == 0) rc = mbedtls_mpi_copy(&impl_->key.Q.X, &src->Q.X);
        if (rc == 0) rc = mbedtls_mpi_copy(&impl_->key.Q.Y, &src->Q.Y);
        if (rc == 0) rc = mbedtls_mpi_copy(&impl_->key.Q.Z, &src->Q.Z);
        if (rc == 0) rc = mbedtls_mpi_copy(&impl_->key.d, &src->d);
    } else if (rc == 0) rc = -1;
    mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&entropy);
    mbedtls_pk_free(&pk);
    return rc == 0;
}

std::vector<uint8_t> EcKey::publicKeyDer() const {
    unsigned char buf[512];
    // Use pk context wrapper for SPKI encoding
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    pk.pk_info = mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY);
    pk.pk_ctx = const_cast<mbedtls_ecp_keypair*>(&impl_->key);
    int rc = mbedtls_pk_write_pubkey_der(&pk, buf, sizeof(buf));
    pk.pk_ctx = nullptr;
    mbedtls_pk_free(&pk);
    if (rc < 0) return {};
    return std::vector<uint8_t>(buf + sizeof(buf) - rc, buf + sizeof(buf));
}

std::vector<uint8_t> EcKey::publicKeyPoint() const {
    unsigned char buf[256];
    size_t len = 0;
    if (mbedtls_ecp_point_write_binary(&impl_->key.grp, &impl_->key.Q, MBEDTLS_ECP_PF_UNCOMPRESSED, &len, buf, sizeof(buf)) != 0)
        return {};
    return std::vector<uint8_t>(buf, buf + len);
}

static bool ecdhCurve(const mbedtls_ecp_keypair* key, const mbedtls_ecp_keypair* peer, mbedtls_ecp_group_id curve,
                      uint8_t* shared, size_t len) {
    mbedtls_ecp_group grp;
    mbedtls_ecp_point result;
    mbedtls_ecp_group_init(&grp);
    mbedtls_ecp_point_init(&result);
    mbedtls_ctr_drbg_context drbg;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_init(&drbg);
    mbedtls_entropy_init(&entropy);
    int rc = mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, nullptr, 0);
    if (rc == 0) rc = mbedtls_ecp_group_load(&grp, curve);
    if (rc == 0) rc = mbedtls_ecp_mul(&grp, &result, &key->d, &peer->Q,
                                      mbedtls_ctr_drbg_random, &drbg);
    if (rc == 0) rc = mbedtls_mpi_write_binary(&result.X, shared, len);
    mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&entropy);
    mbedtls_ecp_point_free(&result);
    mbedtls_ecp_group_free(&grp);
    return rc == 0;
}

bool EcKey::ecdhP256(const EcKey& peer, uint8_t shared[32]) const {
    return ecdhCurve(&impl_->key, &peer.impl_->key, MBEDTLS_ECP_DP_SECP256R1, shared, 32);
}
bool EcKey::ecdhP384(const EcKey& peer, uint8_t shared[48]) const {
    return ecdhCurve(&impl_->key, &peer.impl_->key, MBEDTLS_ECP_DP_SECP384R1, shared, 48);
}

static std::vector<uint8_t> signWithKey(const mbedtls_ecp_keypair& key, mbedtls_ecp_group_id curve,
                                        std::span<const uint8_t> hash) {
    mbedtls_ecdsa_context ctx;
    mbedtls_ecdsa_init(&ctx);
    mbedtls_ctr_drbg_context drbg;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_init(&drbg);
    mbedtls_entropy_init(&entropy);
    std::vector<uint8_t> sig;
    int rc = mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, nullptr, 0);
    if (rc == 0) rc = mbedtls_ecp_group_load(&ctx.grp, curve);
    if (rc == 0) rc = mbedtls_ecp_copy(&ctx.Q, &key.Q);
    if (rc == 0) rc = mbedtls_mpi_copy(&ctx.d, &key.d);
    if (rc == 0) {
        unsigned char buf[256]; size_t len = 0;
        rc = mbedtls_ecdsa_write_signature(&ctx, curve == MBEDTLS_ECP_DP_SECP256R1 ? MBEDTLS_MD_SHA256 : MBEDTLS_MD_SHA384,
                                           hash.data(), hash.size(), buf, sizeof(buf), &len,
                                           mbedtls_ctr_drbg_random, &drbg);
        if (rc == 0) {
            // JWS uses fixed-width raw r||s, not ASN.1 DER.
            unsigned char* p = buf;
            const unsigned char* end = buf + len;
            mbedtls_mpi r, s;
            mbedtls_mpi_init(&r); mbedtls_mpi_init(&s);
            size_t tagLen = 0;
            rc = mbedtls_asn1_get_tag(&p, end, &tagLen, MBEDTLS_ASN1_CONSTRUCTED | MBEDTLS_ASN1_SEQUENCE);
            if (rc == 0) {
                rc = mbedtls_asn1_get_mpi(&p, end, &r);
                if (rc == 0) rc = mbedtls_asn1_get_mpi(&p, end, &s);
            }
            size_t part = curve == MBEDTLS_ECP_DP_SECP256R1 ? 32 : 48;
            if (rc == 0) {
                sig.assign(part * 2, 0);
                mbedtls_mpi_write_binary(&r, sig.data(), part);
                mbedtls_mpi_write_binary(&s, sig.data() + part, part);
            }
            mbedtls_mpi_free(&r); mbedtls_mpi_free(&s);
        }
    }
    mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&entropy);
    mbedtls_ecdsa_free(&ctx);
    return sig;
}

bool EcKey::signP256(std::span<const uint8_t> hash32, std::vector<uint8_t>& out) const {
    out = signWithKey(impl_->key, MBEDTLS_ECP_DP_SECP256R1, hash32);
    return !out.empty();
}
bool EcKey::signP384(std::span<const uint8_t> hash48, std::vector<uint8_t>& out) const {
    out = signWithKey(impl_->key, MBEDTLS_ECP_DP_SECP384R1, hash48);
    return !out.empty();
}

static std::vector<uint8_t> rawSigToDer(std::span<const uint8_t> raw) {
    size_t part = raw.size() / 2;
    if (part == 0 || raw.size() != part * 2) return {};
    auto encodeInt = [](const uint8_t* p, size_t n, std::vector<uint8_t>& out) {
        size_t start = 0;
        while (start + 1 < n && p[start] == 0) ++start;
        bool pad = p[start] & 0x80;
        out.push_back(0x02);
        out.push_back(uint8_t((n - start) + (pad ? 1 : 0)));
        if (pad) out.push_back(0);
        out.insert(out.end(), p + start, p + n);
    };
    std::vector<uint8_t> body;
    encodeInt(raw.data(), part, body);
    encodeInt(raw.data() + part, part, body);
    std::vector<uint8_t> der;
    der.push_back(0x30);
    if (body.size() < 128) der.push_back(uint8_t(body.size()));
    else { der.push_back(uint8_t(0x80 | 1)); der.push_back(uint8_t(body.size())); }
    der.insert(der.end(), body.begin(), body.end());
    return der;
}

static bool verifyWithDer(std::span<const uint8_t> pubDer, std::span<const uint8_t> hash,
                          std::span<const uint8_t> sig, mbedtls_md_type_t md) {
    std::vector<uint8_t> der;
    std::span<const uint8_t> sigDer = sig;
    if (sig.size() == 64 || sig.size() == 96) { der = rawSigToDer(sig); sigDer = der; }
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    if (mbedtls_pk_parse_public_key(&pk, pubDer.data(), pubDer.size()) != 0) { mbedtls_pk_free(&pk); return false; }
    bool ok = mbedtls_pk_verify(&pk, md, hash.data(), hash.size(), sigDer.data(), sigDer.size()) == 0;
    mbedtls_pk_free(&pk);
    return ok;
}
bool verifyEcdsaP256(std::span<const uint8_t> pubDer, std::span<const uint8_t> hash, std::span<const uint8_t> sig) {
    return verifyWithDer(pubDer, hash, sig, MBEDTLS_MD_SHA256);
}
bool verifyEcdsaP384(std::span<const uint8_t> pubDer, std::span<const uint8_t> hash, std::span<const uint8_t> sig) {
    return verifyWithDer(pubDer, hash, sig, MBEDTLS_MD_SHA384);
}

} // namespace obsidian::crypto
