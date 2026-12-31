#include "net/BatchCodec.h"
#include "core/Buffer.h"
#include "core/Crypto.h"
#include "core/Zip.h"
#include "core/Profiler.h"

#include <cstring>
#include <algorithm>

namespace obsidian::net {
namespace {
constexpr uint8_t BATCH_HEADER = 0xfe;

constexpr uint8_t COMPRESSION_FLATE = 0;
constexpr uint8_t COMPRESSION_SNAPPY = 1;
constexpr uint8_t COMPRESSION_NONE = 0xff;
} // namespace

void BatchCodec::enableEncryption(const uint8_t key[32]) {
    std::memcpy(key_.data(), key, 32);
    uint8_t iv[16];
    std::memcpy(iv, key, 12);
    iv[12] = 0; iv[13] = 0; iv[14] = 0; iv[15] = 2;
    encipher_ = std::make_unique<CipherState>();
    encipher_->ctr = std::make_unique<crypto::Aes256Ctr>(key, iv);
    encipher_->key = key_;
    decipher_ = std::make_unique<CipherState>();
    decipher_->ctr = std::make_unique<crypto::Aes256Ctr>(key, iv);
    decipher_->key = key_;
}

std::vector<uint8_t> BatchCodec::encode(const std::vector<std::vector<uint8_t>>& packets) {
    ScopedTimer t("BatchCodec::encode");
    Writer w;
    w.u8(BATCH_HEADER);
    w.u8(compress ? uint8_t(1) : uint8_t(0)); // placeholder compression algorithm id
    size_t bodyStart = w.data().size();
    for (const auto& pk : packets) w.bytes(pk);
    std::vector<uint8_t> out;
    if (compress) {
        std::vector<uint8_t> body(w.data().begin() + bodyStart, w.data().end());
        std::vector<uint8_t> compressed;
        if (body.size() >= size_t(compressionThreshold) && zip::rawDeflate(body, compressed)) {
            out.push_back(BATCH_HEADER);
            out.push_back(COMPRESSION_FLATE);
            out.insert(out.end(), compressed.begin(), compressed.end());
        } else {
            out.assign(w.data().begin(), w.data().end());
            out[1] = COMPRESSION_NONE;
        }
    } else {
        out = w.take();
        out[1] = COMPRESSION_NONE;
    }
    if (encipher_) {
        Writer ctr;
        ctr.u64le(encipher_->counter++);
        std::vector<uint8_t> hashInput;
        hashInput.insert(hashInput.end(), ctr.data().begin(), ctr.data().end());
        hashInput.insert(hashInput.end(), out.begin() + 1, out.end());
        hashInput.insert(hashInput.end(), encipher_->key.begin(), encipher_->key.end());
        uint8_t digest[32];
        crypto::sha256(hashInput.data(), hashInput.size(), digest);
        out.insert(out.end(), digest, digest + 8);
        encipher_->ctr->xorStream(out.data() + 1, out.size() - 1);
    }
    return out;
}

bool BatchCodec::decode(const std::vector<uint8_t>& raw, std::vector<std::vector<uint8_t>>& packets, std::string* error) {
    ScopedTimer t("BatchCodec::decode");
    packets.clear();
    if (raw.empty() || raw[0] != BATCH_HEADER) {
        if (error) *error = "invalid batch header";
        return false;
    }
    std::vector<uint8_t> data(raw.begin() + 1, raw.end());
    if (decipher_) {
        if (data.size() < 8) { if (error) *error = "encrypted batch too short"; return false; }
        decipher_->ctr->xorStream(data.data(), data.size());
        Writer ctr;
        ctr.u64le(decipher_->counter++);
        std::vector<uint8_t> hashInput;
        hashInput.insert(hashInput.end(), ctr.data().begin(), ctr.data().end());
        hashInput.insert(hashInput.end(), data.begin(), data.end() - 8);
        hashInput.insert(hashInput.end(), decipher_->key.begin(), decipher_->key.end());
        uint8_t digest[32];
        crypto::sha256(hashInput.data(), hashInput.size(), digest);
        if (!std::equal(digest, digest + 8, data.end() - 8)) {
            if (error) *error = "invalid batch checksum";
            return false;
        }
        data.resize(data.size() - 8);
    }
    if (data.empty()) return true;
    uint8_t algo = data[0];
    if (algo == COMPRESSION_NONE) {
        data.erase(data.begin());
    } else if (algo == COMPRESSION_FLATE) {
        std::vector<uint8_t> inflated;
        if (!zip::rawInflate(std::span<const uint8_t>(data).subspan(1), inflated)) {
            if (error) *error = "batch raw inflate failed";
            return false;
        }
        data = std::move(inflated);
    } else if (algo == COMPRESSION_SNAPPY) {
        std::vector<uint8_t> inflated;
        if (!zip::snappyInflate(std::span<const uint8_t>(data).subspan(1), inflated)) {
            if (error) *error = "batch snappy inflate failed";
            return false;
        }
        data = std::move(inflated);
    } else {
        if (error) *error = "unknown compression algorithm " + std::to_string(algo);
        return false;
    }
    Reader r(data);
    while (r.remaining()) {
        uint32_t len = r.varu32();
        if (len == 0) continue;
        if (len > r.remaining()) { if (error) *error = "truncated batch packet"; return false; }
        auto span = r.span(len);
        packets.emplace_back(span.begin(), span.end());
        if (packets.size() > 4096) { if (error) *error = "too many packets in batch"; return false; }
    }
    return true;
}

} // namespace obsidian::net
