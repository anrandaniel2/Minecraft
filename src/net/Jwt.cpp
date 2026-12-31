#include "net/Jwt.h"
#include "core/Buffer.h"
#include "core/Log.h"

#include <ctime>
#include <sstream>
#include <iomanip>
#include <algorithm>

namespace obsidian::net {
using json = nlohmann::json;
namespace {

std::string makeUuidFromRandom() {
    auto b = crypto::randomBytes(16);
    std::array<uint8_t, 16> a{};
    std::copy(b.begin(), b.begin() + 16, a.begin());
    a[6] = (a[6] & 0x0f) | 0x30;
    a[8] = (a[8] & 0x3f) | 0x80;
    const char* hex = "0123456789abcdef";
    std::string s;
    for (int i = 0; i < 16; ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) s += '-';
        s += hex[a[i] >> 4]; s += hex[a[i] & 15];
    }
    return s;
}

} // namespace

std::string deriveSelfSignedId(int64_t clientRandomId, std::string_view deviceId) {
    std::vector<uint8_t> input;
    input.reserve(8 + deviceId.size());
    uint64_t bits = static_cast<uint64_t>(clientRandomId);
    for (int i = 0; i < 8; ++i) input.push_back(uint8_t((bits >> (i * 8)) & 0xff));
    input.insert(input.end(), deviceId.begin(), deviceId.end());
    uint8_t digest[16];
    crypto::md5(input.data(), input.size(), digest);
    std::array<uint8_t, 16> id{};
    for (int i = 0; i < 8; ++i) {
        id[i] = digest[7 - i];
        id[8 + i] = digest[15 - i];
    }
    id[6] = (id[6] & 0x0f) | 0x30;
    id[8] = (id[8] & 0x3f) | 0x80;
    const char* hex = "0123456789abcdef";
    std::string s;
    for (int i = 0; i < 16; ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) s += '-';
        s += hex[id[i] >> 4]; s += hex[id[i] & 15];
    }
    return s;
}

std::string makeJwt(const crypto::EcKey& key, const json& payload, const json& extraHeader) {
    auto pubDer = crypto::base64Encode(key.publicKeyDer());
    json header = extraHeader;
    if (!header.contains("alg")) header["alg"] = "ES384";
    if (!header.contains("x5u")) header["x5u"] = pubDer;
    auto hd = header.dump();
    std::string h = crypto::base64UrlEncode(std::vector<uint8_t>(hd.begin(), hd.end()));
    auto pd = payload.dump();
    std::string p = crypto::base64UrlEncode(std::vector<uint8_t>(pd.begin(), pd.end()));
    std::string signingInput = h + "." + p;
    std::vector<uint8_t> input(signingInput.begin(), signingInput.end());
    uint8_t hash[48];
    crypto::sha384(input.data(), input.size(), hash);
    std::vector<uint8_t> sig;
    if (!key.signP384(std::span<const uint8_t>(hash, 48), sig)) return {};
    return signingInput + "." + crypto::base64UrlEncode(sig);
}

bool parseJwt(const std::string& token, json& header, json& payload,
              std::vector<uint8_t>& signature, std::string& signingInput) {
    size_t d1 = token.find('.');
    if (d1 == std::string::npos) return false;
    size_t d2 = token.find('.', d1 + 1);
    if (d2 == std::string::npos) return false;
    std::string h = token.substr(0, d1);
    std::string p = token.substr(d1 + 1, d2 - d1 - 1);
    std::string s = token.substr(d2 + 1);
    auto hb = crypto::base64UrlDecode(h);
    auto pb = crypto::base64UrlDecode(p);
    try {
        header = json::parse(hb.begin(), hb.end());
        payload = json::parse(pb.begin(), pb.end());
    } catch (...) { return false; }
    signature = crypto::base64UrlDecode(s);
    signingInput = token.substr(0, d2);
    return true;
}

std::vector<uint8_t> makeLoginRequest(const LoginIdentity& identity, const crypto::EcKey& key,
                                      int64_t clientRandomId, std::string* outSelfSignedId) {
    std::string deviceId = identity.deviceId.empty() ? makeUuidFromRandom() : identity.deviceId;
    std::string selfId = deriveSelfSignedId(clientRandomId, deviceId);
    if (outSelfSignedId) *outSelfSignedId = selfId;

    int64_t now = std::time(nullptr);
    // Protocol 2259 uses the compact multiplayer token claim keys.
    json claims = {
        {"exp", now + 6 * 3600}, {"nbf", now - 6 * 3600},
        {"aud", "api://auth-minecraft-services/multiplayer"},
        {"ipt", "PlayFab"},
        {"mid", ""}, {"tid", "20CA2"},
        {"cpk", crypto::base64Encode(key.publicKeyDer())},
        {"xid", ""}, {"xname", identity.displayName},
        {"leguuid", selfId}
    };
    std::string token = makeJwt(key, claims);

    // ClientData JWT (fields required by BDS 1.26.x)
    std::vector<uint8_t> skinPixels(64 * 64 * 4, 0);
    for (size_t i = 3; i < skinPixels.size(); i += 4) skinPixels[i] = 255;
    const std::string defaultSkin = crypto::base64Encode(skinPixels);
    const std::string defaultPatch = crypto::base64Encode(
        std::string(R"({"geometry":{"default":"geometry.humanoid.custom"}})"));
    const std::string defaultGeometry = crypto::base64Encode(
        std::string(R"({"format_version":"1.8.0","geometry":{"default.geometry":{"bones":[]}}})"));
    json clientData = {
        {"AnimatedImageData", json::array()},
        {"CapeData", ""}, {"CapeId", ""}, {"CapeImageHeight", 0}, {"CapeImageWidth", 0},
        {"CapeOnClassicSkin", false},
        {"ClientRandomId", clientRandomId},
        {"CurrentInputMode", identity.deviceOs == 1 ? 1 : 2},
        {"DefaultInputMode", identity.deviceOs == 1 ? 1 : 2},
        {"DeviceModel", "(Standard system devices) System devices"},
        {"DeviceOS", identity.deviceOs},
        {"DeviceId", deviceId},
        {"GameVersion", "1.26.70"},
        {"GuiScale", 0},
        {"LanguageCode", identity.languageCode},
        {"PersonaSkin", false},
        {"PlatformOfflineId", ""}, {"PlatformOnlineId", ""},
        {"PremiumSkin", false},
        {"SelfSignedId", selfId},
        {"ServerAddress", identity.serverAddress},
        {"SkinAnimationData", ""},
        {"SkinData", defaultSkin},
        {"SkinGeometryData", defaultGeometry},
        {"SkinGeometryDataEngineVersion", crypto::base64Encode(std::string("0.0.0"))},
        {"SkinId", "c18e65aa-7b21-4637-9b63-8ad63622ef01_Alex"},
        {"PlayFabId", ""},
        {"SkinImageHeight", 64}, {"SkinImageWidth", 64},
        {"SkinResourcePatch", defaultPatch},
        {"SkinColor", "#b37b62"},
        {"ArmSize", "wide"},
        {"PersonaPieces", json::array()},
        {"PieceTintColors", json::array()},
        {"ThirdPartyName", identity.displayName},
        {"UIProfile", 1},
        {"TrustedSkin", true},
        {"OverrideSkin", false},
        {"CompatibleWithClientSideChunkGen", false},
        {"MaxViewDistance", 16},
        {"MemoryTier", 2},
        {"PlatformType", identity.deviceOs == 1 ? 2 : 1},
        {"GraphicsMode", 0},
        {"OwnedCustomSkins", json::array()},
        {"NewSkinId", ""}, {"NewSkinResourcePatch", ""},
        {"NewSkinGeometryData", ""}, {"NewSkinAnimationData", ""},
        {"NewSkinData", defaultSkin},
        {"NewSkinImageHeight", 64}, {"NewSkinImageWidth", 64},
        {"NewCapeData", ""}, {"NewCapeImageHeight", 0}, {"NewCapeImageWidth", 0},
        {"NewSkinColor", "#b37b62"},
        {"NewArmSize", "wide"},
        {"NewPersonaPieces", json::array()},
        {"NewPieceTintColors", json::array()}
    };
    std::string rawToken = makeJwt(key, clientData);

    json request = {{"AuthenticationType", 2}, {"Token", token}};
    std::string chain = request.dump() + "\n";
    Writer w;
    w.i32le(static_cast<int32_t>(chain.size()));
    w.raw(chain.data(), chain.size());
    w.i32le(static_cast<int32_t>(rawToken.size()));
    w.raw(rawToken.data(), rawToken.size());
    return w.take();
}

bool processServerHandshake(const std::string& jwt, const crypto::EcKey& clientKey,
                            uint8_t outKey[32], std::string* error) {
    json header, payload;
    std::vector<uint8_t> sig;
    std::string signingInput;
    if (!parseJwt(jwt, header, payload, sig, signingInput)) {
        if (error) *error = "malformed ServerToClientHandshake JWT";
        return false;
    }
    if (!header.contains("x5u") || !header["x5u"].is_string()) {
        if (error) *error = "handshake JWT missing x5u public key";
        return false;
    }
    auto pubDer = crypto::base64Decode(header["x5u"].get<std::string>());
    if (!payload.contains("salt") || !payload["salt"].is_string()) {
        if (error) *error = "handshake JWT missing salt";
        return false;
    }
    std::string saltB64 = payload["salt"].get<std::string>();
    while (!saltB64.empty() && saltB64.back() == '=') saltB64.pop_back();
    auto salt = crypto::base64Decode(saltB64);

    // Verify ES384 signature over signingInput
    std::vector<uint8_t> input(signingInput.begin(), signingInput.end());
    uint8_t hash[48];
    crypto::sha384(input.data(), input.size(), hash);
    if (!crypto::verifyEcdsaP384(pubDer, std::span<const uint8_t>(hash, 48), sig)) {
        if (error) *error = "handshake JWT signature verification failed";
        return false;
    }

    crypto::EcKey serverKey;
    if (!serverKey.parsePublicKeyDer(pubDer)) {
        if (error) *error = "invalid server public key";
        return false;
    }
    uint8_t shared[48]{};
    if (!clientKey.ecdhP384(serverKey, shared)) {
        if (error) *error = "ECDH key agreement failed";
        return false;
    }
    std::vector<uint8_t> material;
    material.insert(material.end(), salt.begin(), salt.end());
    material.insert(material.end(), shared, shared + 48);
    crypto::sha256(material.data(), material.size(), outKey);
    return true;
}

} // namespace obsidian::net
