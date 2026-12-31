#include "net/Packets.h"
#include "core/Log.h"

#include <algorithm>

namespace obsidian::net {
namespace {
void readGameRule(Reader& r, std::string& name, nbt::Value& value) {
    name = r.string();
    (void)r.boolean(); // canBeModifiedByPlayer
    uint32_t type = r.varu32();
    switch (type) {
    case 0: value = nullptr; break;
    case 1: value = r.boolean(); break;
    case 2: value = r.u32le(); break;
    case 3: value = r.f32le(); break;
    default: throw BufferError("unknown game rule type");
    }
}
void readResourcePackInfo(Reader& r, ResourcePackInfo& p) {
    auto id = r.uuid();
    static const char* hex = "0123456789abcdef";
    for (size_t i = 0; i < id.size(); ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) p.uuid += '-';
        p.uuid += hex[id[i] >> 4]; p.uuid += hex[id[i] & 15];
    }
    p.version = r.string(); p.size = r.u64le();
    p.encryptionKey = r.string(); p.subName = r.string();
    (void)r.string(); // contentIdentity
    (void)r.boolean(); // hasScripts
    (void)r.boolean(); // addonPack
    (void)r.boolean(); // rtxEnabled
    (void)r.string(); // downloadURL
}
void readResourcePackStackEntry(Reader& r, ResourcePackStackEntry& p) {
    p.uuid = r.string(); p.version = r.string(); p.subName = r.string();
}
} // namespace

std::vector<uint8_t> serializePacket(const Packet& pk) {
    Writer w;
    w.varu32(pk.protocolId());
    pk.encode(w);
    return w.take();
}

ItemStack readItemStack(Reader& r) {
    ItemStack s;
    s.networkId = r.vari32();
    if (s.networkId == 0) {
        if (r.remaining() >= 2) { s.count = r.u16le(); s.metadataValue = r.varu32(); }
        return s;
    }
    s.count = r.u16le();
    s.metadataValue = r.varu32();
    s.blockRuntimeId = r.vari32();
    s.extra = r.bytes();
    return s;
}
void writeItemStack(Writer& w, const ItemStack& s) {
    w.vari32(s.networkId);
    w.u16le(s.count);
    w.varu32(s.metadataValue);
    w.vari32(s.blockRuntimeId);
    w.bytes(s.extra);
}

uint32_t readEntityDataType(Reader& r, nbt::Value& value) {
    uint32_t type = r.varu32();
    uint8_t legacyType = r.u8();
    (void)legacyType;
    switch (type) {
    case 0: value = r.u8(); break;
    case 1: value = r.i16le(); break;
    case 2: value = r.vari32(); break;
    case 3: value = r.f32le(); break;
    case 4: value = r.string(); break;
    case 5: {
        auto raw = r.bytes();
        if (!raw.empty()) { try { value = nbt::parse(raw); } catch (...) { value = nullptr; } }
        else value = nullptr;
        break;
    }
    case 6: {
        auto x = r.vari32(), y = r.vari32(), z = r.vari32();
        value = nbt::Value::array({x, y, z});
        break;
    }
    case 7: value = r.i64le(); break;
    case 8: {
        float x = r.f32le(), y = r.f32le(), z = r.f32le();
        value = nbt::Value::array({x, y, z});
        break;
    }
    default: throw BufferError("unknown entity metadata type " + std::to_string(type));
    }
    return type;
}
std::vector<EntityDataEntry> readEntityMetadata(Reader& r) {
    uint32_t count = r.varu32();
    if (count > 1024) throw BufferError("entity metadata count too large");
    std::vector<EntityDataEntry> out;
    out.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        EntityDataEntry e;
        e.key = r.varu32();
        e.type = readEntityDataType(r, e.value);
        out.push_back(std::move(e));
    }
    return out;
}

void ResourcePacksInfo::decode(Reader& r) {
    texturePackRequired = r.boolean(); hasAddons = r.boolean();
    hasScripts = r.boolean(); forceDisableVibrantVisuals = r.boolean();
    worldTemplateUuid = r.uuid(); worldTemplateVersion = r.string();
    uint32_t count = r.varu32();
    for (uint32_t i = 0; i < count && r.remaining(); ++i) {
        ResourcePackInfo p; readResourcePackInfo(r, p); packs.push_back(std::move(p));
    }
}
void ResourcePackStack::decode(Reader& r) {
    texturePackRequired = r.boolean();
    uint32_t count = r.varu32();
    for (uint32_t i = 0; i < count && r.remaining(); ++i) {
        ResourcePackStackEntry e; readResourcePackStackEntry(r, e); packs.push_back(std::move(e));
    }
    baseGameVersion = r.string();
    uint32_t expCount = r.u32le();
    for (uint32_t i = 0; i < expCount && r.remaining(); ++i) {
        std::string name = r.string(); bool enabled = r.boolean();
        experiments.emplace_back(std::move(name), enabled);
    }
    if (r.remaining()) experimentsPreviouslyToggled = r.boolean();
    if (r.remaining()) editorPackTypes = r.u8();
}
void ResourcePackClientResponse::encode(Writer& w) const {
    static const char* names[] = {"cancel", "downloading", "downloadingfinished", "resourcepackstackfinished"};
    w.varu32(response);
    w.string(response < 4 ? names[response] : "");
    if (response == 1) {
        w.varu32(uint32_t(packsToDownload.size()));
        for (auto& p : packsToDownload) w.string(p);
    }
}
void ResourcePackClientResponse::decode(Reader& r) {
    response = r.varu32(); (void)r.string();
    if (response == 1) { uint32_t n = r.varu32(); for (uint32_t i = 0; i < n && r.remaining(); ++i) packsToDownload.push_back(r.string()); }
}
void SubChunkRequest::decode(Reader& r) {
    dimension = r.vari32(); uint32_t n = r.varu32();
    for (uint32_t i = 0; i < n && r.remaining(); ++i) offsets.push_back({r.vari32(), r.vari32(), r.vari32()});
    position = {r.i32le(), r.i32le(), r.i32le()};
}
void ResourcePackDataInfo::decode(Reader& r) {
    uuid = r.string(); chunkSize = r.u32le(); chunkCount = r.u32le(); size = r.u64le();
    hash = r.bytes(); premium = r.boolean(); packType = r.u8();
}
void ResourcePackChunkData::decode(Reader& r) {
    uuid = r.string(); chunkIndex = r.u32le(); dataOffset = r.u64le(); data = r.bytes();
}

void StartGame::decode(Reader& r) {
    entityUniqueId = r.vari64();
    entityRuntimeId = r.varu64();
    playerGameMode = r.vari32();
    playerPosition = {r.f32le(), r.f32le(), r.f32le()};
    pitch = r.f32le(); yaw = r.f32le();
    worldSeed = r.i64le();
    spawnBiomeType = r.i16le();
    userDefinedBiomeName = r.string();
    dimension = r.vari32(); generator = r.vari32(); worldGameMode = r.vari32();
    hardcore = r.boolean(); difficulty = r.vari32();
    worldSpawn = {r.vari32(), r.vari32(), r.vari32()};
    achievementsDisabled = r.boolean();
    editorWorldType = r.vari32();
    createdInEditor = r.boolean(); exportedFromEditor = r.boolean();
    editorLevelMigrationVersion = r.i8();
    dayCycleLockTime = r.vari32();
    educationEditionOffer = r.varu32();
    educationFeaturesEnabled = r.boolean();
    educationProductId = r.string();
    rainLevel = r.f32le(); lightningLevel = r.f32le();
    confirmedPlatformLockedContent = r.boolean();
    multiplayerGame = r.boolean(); lanBroadcastEnabled = r.boolean();
    xblBroadcastMode = r.vari32(); platformBroadcastMode = r.vari32();
    commandsEnabled = r.boolean(); texturePackRequired = r.boolean();
    uint32_t ruleCount = r.varu32();
    for (uint32_t i = 0; i < ruleCount && r.remaining(); ++i) {
        std::string name; nbt::Value v; readGameRule(r, name, v);
        gameRules.emplace_back(std::move(name), std::move(v));
    }
    uint32_t expCount = r.u32le();
    for (uint32_t i = 0; i < expCount && r.remaining(); ++i) {
        std::string name = r.string(); bool on = r.boolean();
        experiments.emplace_back(std::move(name), on);
    }
    experimentsPreviouslyToggled = r.boolean();
    bonusChestEnabled = r.boolean(); startWithMapEnabled = r.boolean();
    playerPermissions = r.u8();
    serverChunkTickRadius = r.i32le();
    hasLockedBehaviourPack = r.boolean(); hasLockedTexturePack = r.boolean();
    fromLockedWorldTemplate = r.boolean(); msaGamerTagsOnly = r.boolean();
    fromWorldTemplate = r.boolean(); worldTemplateSettingsLocked = r.boolean();
    onlySpawnV1Villagers = r.boolean(); personaDisabled = r.boolean();
    customSkinsDisabled = r.boolean(); emoteChatMuted = r.boolean();
    baseGameVersion = r.string();
    limitedWorldWidth = r.i32le(); limitedWorldDepth = r.i32le();
    newNether = r.boolean();
    { // EducationSharedResourceURI = two strings (buttonName, linkURI)
        (void)r.string(); (void)r.string();
    }
    if (r.remaining()) {
        bool present = r.boolean();
        bool val = present && r.remaining() ? r.boolean() : false;
        if (present) forceExperimentalGameplay = val;
    }
    chatRestrictionLevel = r.u8();
    disablePlayerInteractions = r.boolean();
    serverEditorConnectionPolicy = r.vari32();
    allowAnonymousBlockDropsInEditorWorlds = r.boolean();
    levelId = r.string(); worldName = r.string(); templateContentIdentity = r.string();
    trial = r.boolean();
    playerMovementSettings.rewindHistorySize = r.vari32();
    playerMovementSettings.serverAuthoritativeBlockBreaking = r.boolean();
    time = r.i64le();
    enchantmentSeed = r.vari32();
    uint32_t blockCount = r.varu32();
    if (blockCount > 20000) throw BufferError("StartGame block palette too large");
    blocks.reserve(blockCount);
    for (uint32_t i = 0; i < blockCount && r.remaining(); ++i) {
        BlockDefinition def;
        def.name = r.string();
        size_t consumed = 0;
        try { def.states = nbt::parse(std::span<const uint8_t>(r.ptr(), r.remaining()), &consumed); }
        catch (...) { def.states = nullptr; }
        r.skip(consumed);
        blocks.push_back(std::move(def));
    }
    multiplayerCorrelationId = r.string();
    serverAuthoritativeInventory = r.boolean();
    gameVersion = r.string();
    size_t consumed = 0;
    try { propertyData = nbt::parse(std::span<const uint8_t>(r.ptr(), r.remaining()), &consumed); }
    catch (...) { propertyData = nullptr; }
    r.skip(consumed);
    serverBlockStateChecksum = r.u64le();
    worldTemplateId = r.uuid();
    clientSideGeneration = r.boolean();
    useBlockNetworkIdHashes = r.boolean();
    serverAuthoritativeSound = r.boolean();
    if (r.remaining()) { // optional ServerJoinInformation (CompoundTag)
        size_t consumed = 0;
        try { (void)nbt::parse(std::span<const uint8_t>(r.ptr(), r.remaining()), &consumed); }
        catch (...) { consumed = 0; }
        r.skip(consumed);
    }
    if (r.remaining()) serverId = r.string();
    if (r.remaining()) scenarioId = r.string();
    if (r.remaining()) worldId = r.string();
    if (r.remaining()) ownerId = r.string();
}

void LevelChunk::decode(Reader& r) {
    position = {r.vari32(), r.vari32()};
    dimension = r.vari32();
    subChunkCount = r.varu32();
    if (r.remaining()) {
        // Optional<int32>: bool present + varint
        if (r.boolean()) subChunkLimit = r.vari32();
    }
    cacheEnabled = r.boolean();
    uint32_t hashCount = r.varu32();
    for (uint32_t i = 0; i < hashCount && r.remaining(); ++i) blobHashes.push_back(r.u64le());
    payload = r.bytes();
    if (r.remaining()) clientBiomeUpdate = r.boolean();
}
void SubChunk::decode(Reader& r) {
    cacheEnabled = r.boolean();
    dimension = r.vari32();
    position = {r.i32le(), r.i32le(), r.i32le()};
    uint32_t count = r.varu32();
    auto skipHeightMap = [&]() {
        for (int i = 0; i < 16 && r.remaining(); ++i) {
            uint32_t n = r.varu32();
            r.skip(size_t(n));
        }
    };
    for (uint32_t i = 0; i < count && r.remaining(); ++i) {
        SubChunkEntry e;
        e.offsetX = static_cast<int8_t>(r.u8());
        e.offsetY = static_cast<int8_t>(r.u8());
        e.offsetZ = static_cast<int8_t>(r.u8());
        e.result = r.u8();
        if (r.boolean()) e.payload = r.bytes();
        e.heightMapType = r.u8();
        if (r.boolean()) skipHeightMap();
        e.renderHeightMapType = r.u8();
        if (r.boolean()) skipHeightMap();
        if (r.boolean()) { e.blobHashPresent = true; e.blobHash = r.u64le(); }
        entries.push_back(std::move(e));
    }
}
void SubChunkRequest::encode(Writer& w) const {
    w.vari32(dimension);
    w.varu32(uint32_t(offsets.size()));
    for (auto& o : offsets) { w.vari32(o.x); w.vari32(o.y); w.vari32(o.z); }
    w.i32le(position.x); w.i32le(position.y); w.i32le(position.z);
}
void UpdateBlock::decode(Reader& r) {
    position = {r.vari32(), r.vari32(), r.vari32()};
    newBlockRuntimeId = r.varu32(); flags = r.varu32(); layer = r.varu32();
}
void UpdateSubChunkBlocks::decode(Reader& r) {
    position = {r.vari32(), r.vari32(), r.vari32()};
    auto readList = [&](std::vector<UpdateSubChunkBlocksEntry>& out) {
        uint32_t n = r.varu32();
        for (uint32_t i = 0; i < n && r.remaining(); ++i) {
            UpdateSubChunkBlocksEntry e;
            e.position = {r.vari32(), r.vari32(), r.vari32()};
            e.blockRuntimeId = r.varu32();
            e.flags = r.varu32();
            out.push_back(e);
        }
    };
    readList(blocks);
    readList(extra);
}
void NetworkChunkPublisherUpdate::decode(Reader& r) {
    position = {r.vari32(), r.vari32(), r.vari32()};
    radius = r.varu32();
    uint32_t count = r.u32le();
    for (uint32_t i = 0; i < count && r.remaining(); ++i) {
        savedChunks.push_back({r.vari32(), r.vari32()});
    }
}
void BiomeDefinitionList::decode(Reader& r) {
    auto raw = r.fixedBytes(r.remaining());
    try { biomes = nbt::parse(raw); } catch (...) { biomes = nullptr; }
}
void SetSpawnPosition::decode(Reader& r) {
    spawnType = r.vari32();
    position = {r.vari32(), r.vari32(), r.vari32()};
    dimension = r.vari32();
    requestedPosition = {r.vari32(), r.vari32(), r.vari32()};
}
void GameRulesChanged::decode(Reader& r) {
    uint32_t count = r.varu32();
    for (uint32_t i = 0; i < count && r.remaining(); ++i) {
        std::string name; nbt::Value v; readGameRule(r, name, v);
        rules.emplace_back(std::move(name), std::move(v));
    }
}

void AddPlayer::decode(Reader& r) {
    uuid = r.uuid(); username = r.string(); entityRuntimeId = r.varu64();
    platformChatId = r.string();
    position = {r.f32le(), r.f32le(), r.f32le()};
    velocity = {r.f32le(), r.f32le(), r.f32le()};
    pitch = r.f32le(); yaw = r.f32le(); headYaw = r.f32le();
    uint32_t itemCount = r.varu32();
    for (uint32_t i = 0; i < itemCount && r.remaining(); ++i) {
        auto item = readItemStack(r);
        equipment.insert(equipment.end(), item.extra.begin(), item.extra.end());
    }
    metadata = readEntityMetadata(r);
}
void AddActor::decode(Reader& r) {
    entityRuntimeId = r.varu64(); entityUniqueId = r.vari64();
    entityType = r.string();
    position = {r.f32le(), r.f32le(), r.f32le()};
    velocity = {r.f32le(), r.f32le(), r.f32le()};
    pitch = r.f32le(); yaw = r.f32le(); headYaw = r.f32le();
    metadata = readEntityMetadata(r);
    if (r.remaining()) {
        uint32_t n = r.varu32();
        for (uint32_t i = 0; i < n && r.remaining(); ++i) (void)readItemStack(r);
    }
}
void MovePlayer::encode(Writer& w) const {
    w.varu64(entityRuntimeId);
    w.f32le(position.x); w.f32le(position.y); w.f32le(position.z);
    w.f32le(pitch); w.f32le(yaw); w.f32le(headYaw);
    w.u8(mode); w.boolean(onGround); w.varu64(riddenEntityRuntimeId);
    if (tick) w.varu64(tick);
}
void MovePlayer::decode(Reader& r) {
    entityRuntimeId = r.varu64();
    position = {r.f32le(), r.f32le(), r.f32le()};
    pitch = r.f32le(); yaw = r.f32le(); headYaw = r.f32le();
    mode = r.u8(); onGround = r.boolean();
    riddenEntityRuntimeId = r.varu64();
    if (r.remaining()) tick = r.varu64();
}
void SetActorData::decode(Reader& r) {
    entityRuntimeId = r.varu64();
    metadata = readEntityMetadata(r);
    if (r.remaining()) tick = r.varu64();
}
void SetActorMotion::decode(Reader& r) {
    entityRuntimeId = r.varu64();
    velocity = {r.f32le(), r.f32le(), r.f32le()};
    if (r.remaining()) tick = r.varu64();
}
void Animate::decode(Reader& r) {
    animation = r.u8(); entityRuntimeId = r.varu64(); blendSpeed = r.f32le();
    if (r.remaining() && r.boolean()) (void)r.varu32();
    if (r.remaining()) (void)r.u8();
}
void PlayerList::decode(Reader& r) {
    uint32_t count = r.varu32();
    for (uint32_t i = 0; i < count && r.remaining(); ++i) {
        Entry e;
        e.uuid = r.uuid();
        e.entityUniqueId = r.vari64();
        if (r.remaining()) {
            e.username = r.string(); e.xuid = r.string(); e.platformChatId = r.string();
            e.title = r.string(); e.buildPlatform = r.i32le();
        }
        entries.push_back(std::move(e));
    }
}
void AdventureSettings::decode(Reader& r) {
    flags = r.varu32();
    uint32_t commandPermission = r.varu32();
    flags2 = r.varu32();
    playerPermission = r.varu32();
    customFlags = r.vari32();
    if (r.remaining()) entityUniqueId = r.vari64();
    (void)commandPermission;
}
void Respawn::decode(Reader& r) {
    position = {r.f32le(), r.f32le(), r.f32le()};
    (void)r.u8();
    entityRuntimeId = r.varu64();
}
void ChangeDimension::decode(Reader& r) {
    dimension = r.vari32();
    position = {r.f32le(), r.f32le(), r.f32le()};
    respawn = r.boolean();
    if (r.remaining() && r.boolean()) loadingScreenId = r.i32le();
}

void PlayerAuthInput::setFlag(InputFlag f, bool on) {
    int32_t v = static_cast<int32_t>(f);
    auto it = std::find(inputFlags.begin(), inputFlags.end(), v);
    if (on && it == inputFlags.end()) inputFlags.push_back(v);
    else if (!on && it != inputFlags.end()) inputFlags.erase(it);
}
void PlayerAuthInput::encode(Writer& w) const {
    w.f32le(pitch); w.f32le(yaw);
    w.f32le(position.x); w.f32le(position.y); w.f32le(position.z);
    w.f32le(moveVector.x); w.f32le(moveVector.y);
    w.f32le(headYaw);
    w.varu32(uint32_t(inputFlags.size()));
    for (int32_t f : inputFlags) w.vari32(f);
    w.varu32(inputMode); w.varu32(playMode);
    w.vari32(interactionModel);
    w.f32le(interactPitch); w.f32le(interactYaw);
    w.varu64(tick);
    w.f32le(delta.x); w.f32le(delta.y); w.f32le(delta.z);
    w.boolean(false); // optional ItemInteractionData
    w.boolean(false); // optional ItemStackRequest
    w.boolean(false); // optional BlockActions
    w.f32le(analogueMoveVector.x); w.f32le(analogueMoveVector.y);
    w.f32le(cameraOrientation.x); w.f32le(cameraOrientation.y); w.f32le(cameraOrientation.z);
    w.f32le(rawMoveVector.x); w.f32le(rawMoveVector.y);
}
void PlayerAuthInput::decode(Reader& r) {
    pitch = r.f32le(); yaw = r.f32le();
    position = {r.f32le(), r.f32le(), r.f32le()};
    moveVector = {r.f32le(), r.f32le()};
    headYaw = r.f32le();
    uint32_t flagCount = r.varu32();
    for (uint32_t i = 0; i < flagCount && r.remaining(); ++i) inputFlags.push_back(r.vari32());
    inputMode = r.varu32(); playMode = r.varu32(); interactionModel = r.vari32();
    interactPitch = r.f32le(); interactYaw = r.f32le();
    tick = r.varu64();
    delta = {r.f32le(), r.f32le(), r.f32le()};
    if (r.remaining() && r.boolean()) { /* ItemInteractionData skipped */ }
    if (r.remaining() && r.boolean()) { /* ItemStackRequest skipped */ }
    if (r.remaining() && r.boolean()) { /* BlockActions skipped */ }
    if (r.remaining() >= 8) analogueMoveVector = {r.f32le(), r.f32le()};
    if (r.remaining() >= 12) cameraOrientation = {r.f32le(), r.f32le(), r.f32le()};
    if (r.remaining() >= 8) rawMoveVector = {r.f32le(), r.f32le()};
}
void InventoryContent::decode(Reader& r) {
    windowId = r.varu32();
    uint32_t n = r.varu32();
    for (uint32_t i = 0; i < n && r.remaining(); ++i) contents.push_back(readItemStack(r));
}
void InventorySlot::decode(Reader& r) {
    windowId = r.varu32(); slot = r.varu32();
    if (r.remaining() && r.boolean()) { /* container data */ }
    if (r.remaining() && r.boolean()) { (void)readItemStack(r); }
    item = readItemStack(r);
}
void CreativeContent::decode(Reader& r) {
    uint32_t groups = r.varu32();
    for (uint32_t i = 0; i < groups && r.remaining(); ++i) {
        (void)r.string(); (void)r.string();
        uint32_t n = r.varu32();
        for (uint32_t j = 0; j < n && r.remaining(); ++j) (void)readItemStack(r);
    }
    uint32_t n = r.varu32();
    for (uint32_t i = 0; i < n && r.remaining(); ++i) items.push_back(readItemStack(r));
}
void MobEquipment::encode(Writer& w) const {
    w.varu64(entityRuntimeId);
    writeItemStack(w, item);
    w.u8(inventorySlot); w.u8(hotbarSlot); w.u8(windowId);
}
void MobEquipment::decode(Reader& r) {
    entityRuntimeId = r.varu64(); item = readItemStack(r);
    inventorySlot = r.u8(); hotbarSlot = r.u8(); windowId = r.u8();
}
void ContainerOpen::decode(Reader& r) {
    windowId = r.u8(); windowType = r.u8();
    position = {r.vari32(), r.vari32(), r.vari32()};
    containerEntityUniqueId = r.vari64();
}
void InventoryTransaction::encode(Writer& w) const {
    w.vari32(legacyRequestId);
    bool hasLegacy = false;
    if (transactionType == 0 && !legacyRequestId) hasLegacy = false;
    w.boolean(hasLegacy);
    if (hasLegacy) w.bytes(legacySetItemSlots);
    w.vari32(transactionType);
    w.varu32(uint32_t(actions.size()));
    for (const auto& a : actions) {
        w.varu32(a.sourceType);
        w.boolean(a.hasWindowId);
        if (a.hasWindowId) w.vari32(int32_t(a.windowId));
        w.boolean(a.hasSourceFlags);
        if (a.hasSourceFlags) w.varu32(a.sourceFlags);
        w.varu32(a.inventorySlot);
        writeItemStack(w, a.oldItem);
        writeItemStack(w, a.newItem);
    }
    if (transactionType == 2) {
        w.vari32(useItem.actionType);
        w.u8(useItem.triggerType);
        w.vari32(useItem.blockPosition.x); w.vari32(useItem.blockPosition.y); w.vari32(useItem.blockPosition.z);
        w.u8(useItem.blockFace);
        w.vari32(useItem.hotBarSlot);
        w.u8(useItem.hand);
        writeItemStack(w, useItem.heldItem);
        w.f32le(useItem.position.x); w.f32le(useItem.position.y); w.f32le(useItem.position.z);
        w.f32le(useItem.clickedPosition.x); w.f32le(useItem.clickedPosition.y); w.f32le(useItem.clickedPosition.z);
        w.varu32(useItem.blockRuntimeId);
        w.u8(useItem.clientPrediction);
        w.u8(useItem.clientCooldownState);
    } else if (transactionType == 3) {
        w.varu64(0);
        w.vari32(0); w.vari32(useItem.hotBarSlot); w.u8(useItem.hand);
        writeItemStack(w, useItem.heldItem);
        w.f32le(useItem.position.x); w.f32le(useItem.position.y); w.f32le(useItem.position.z);
        w.f32le(useItem.clickedPosition.x); w.f32le(useItem.clickedPosition.y); w.f32le(useItem.clickedPosition.z);
    } else if (transactionType == 4) {
        w.vari32(0); w.vari32(useItem.hotBarSlot);
        writeItemStack(w, useItem.heldItem);
        w.f32le(useItem.position.x); w.f32le(useItem.position.y); w.f32le(useItem.position.z);
        w.u8(useItem.hand);
    }
}
void InventoryTransaction::decode(Reader& r) {
    legacyRequestId = r.vari32();
    hasLegacy = r.boolean();
    if (hasLegacy) legacySetItemSlots = r.bytes();
    transactionType = r.vari32();
    uint32_t n = r.varu32();
    actions.resize(n);
    for (auto& a : actions) {
        a.sourceType = r.varu32();
        a.hasWindowId = r.boolean();
        if (a.hasWindowId) a.windowId = int8_t(r.vari32());
        a.hasSourceFlags = r.boolean();
        if (a.hasSourceFlags) a.sourceFlags = r.varu32();
        a.inventorySlot = r.varu32();
        a.oldItem = readItemStack(r);
        a.newItem = readItemStack(r);
    }
    if (transactionType == 2) {
        useItem.actionType = r.vari32();
        useItem.triggerType = r.u8();
        useItem.blockPosition = {r.vari32(), r.vari32(), r.vari32()};
        useItem.blockFace = r.u8();
        useItem.hotBarSlot = r.vari32();
        useItem.hand = r.u8();
        useItem.heldItem = readItemStack(r);
        useItem.position = {r.f32le(), r.f32le(), r.f32le()};
        useItem.clickedPosition = {r.f32le(), r.f32le(), r.f32le()};
        useItem.blockRuntimeId = r.varu32();
        useItem.clientPrediction = r.u8();
        useItem.clientCooldownState = r.u8();
    } else if (transactionType == 3) {
        r.varu64();
        useItem.actionType = r.vari32();
        useItem.hotBarSlot = r.vari32();
        useItem.hand = r.u8();
        useItem.heldItem = readItemStack(r);
        useItem.position = {r.f32le(), r.f32le(), r.f32le()};
        useItem.clickedPosition = {r.f32le(), r.f32le(), r.f32le()};
    } else if (transactionType == 4) {
        useItem.actionType = r.vari32();
        useItem.hotBarSlot = r.vari32();
        useItem.heldItem = readItemStack(r);
        useItem.position = {r.f32le(), r.f32le(), r.f32le()};
        useItem.hand = r.u8();
    }
}

void PlayerAction::encode(Writer& w) const {
    w.varu64(entityRuntimeId);
    w.vari32(actionType);
    w.vari32(blockPosition.x); w.vari32(blockPosition.y); w.vari32(blockPosition.z);
    w.vari32(resultPosition.x); w.vari32(resultPosition.y); w.vari32(resultPosition.z);
    w.vari32(face);
}
void PlayerAction::decode(Reader& r) {
    entityRuntimeId = r.varu64(); actionType = r.vari32();
    blockPosition = {r.vari32(), r.vari32(), r.vari32()};
    resultPosition = {r.vari32(), r.vari32(), r.vari32()};
    face = r.vari32();
}
void Interact::decode(Reader& r) {
    interactType = r.u8(); entityRuntimeId = r.varu64();
    if (r.boolean() && r.remaining() >= 12) position = {int32_t(r.f32le()), int32_t(r.f32le()), int32_t(r.f32le())};
}
void Interact::encode(Writer& w) const {
    w.u8(interactType);
    w.varu64(entityRuntimeId);
    if (interactType < 3) {
        w.boolean(true);
        w.f32le(float(position.x) + 0.5f); w.f32le(float(position.y) + 0.5f); w.f32le(float(position.z) + 0.5f);
    }
}
void Text::encode(Writer& w) const {
    bool authored = (type == 1 || type == 7 || type == 8);
    bool withParams = (type == 2 || type == 3 || type == 4);
    w.boolean(withParams);
    w.u8(authored ? 1 : (withParams ? 2 : 0));
    w.u8(type);
    if (authored) { w.string(sourceName); w.string(message); }
    else {
        w.string(message);
        if (withParams) { w.varu32(0); w.boolean(false); }
    }
    w.string(""); // XUID
    w.string(""); // platformChatId
    w.boolean(false); // optional filteredMessage
}
void Text::decode(Reader& r) {
    (void)r.boolean(); // needsTranslation
    uint8_t category = r.u8();
    type = r.u8();
    (void)category;
    if (type == 1 || type == 7 || type == 8) {
        sourceName = r.string(); message = r.string();
    } else {
        message = r.string();
        if (type == 2 || type == 3 || type == 4) { // Translation, Popup, JukeboxPopup
            uint32_t n = r.varu32();
            for (uint32_t i = 0; i < n && r.remaining(); ++i) (void)r.string();
            (void)r.boolean();
        }
    }
    if (r.remaining()) sourceXuid = r.string();
    if (r.remaining()) platformChatId = r.string();
    if (r.remaining() && r.boolean() && r.remaining()) filteredMessage = r.string();
}
void LevelEvent::decode(Reader& r) {
    eventId = r.vari32();
    position = {r.f32le(), r.f32le(), r.f32le()};
    eventData = r.vari32();
}
void CommandRequest::decode(Reader& r) {
    command = r.string();
    // CommandOriginData: type(uuid), uuid, requestId, playerRuntimeId, (optional entity type)
    uint32_t originType = r.varu32();
    (void)originType; (void)r.uuid(); (void)r.string(); (void)r.vari64();
    if (r.remaining()) requiresCmdBlockExecution = r.boolean();
}

template <typename T>
static std::unique_ptr<Packet> decodeAs(Reader& r, uint32_t id) {
    auto p = std::make_unique<T>();
    try { p->decode(r); } catch (const BufferError& e) {
        Log::warn(std::string("packet decode error (id=") + std::to_string(id) + "): " + e.what());
        return nullptr;
    }
    return p;
}

std::unique_ptr<Packet> deserializePacket(uint32_t id, const std::vector<uint8_t>& body) {
    Reader r(body);
    switch (PacketId(id)) {
    case PacketId::IDNetworkSettings: return decodeAs<NetworkSettings>(r, id);
    case PacketId::IDPlayStatus: return decodeAs<PlayStatus>(r, id);
    case PacketId::IDServerToClientHandshake: return decodeAs<ServerToClientHandshake>(r, id);
    case PacketId::IDDisconnect: return decodeAs<Disconnect>(r, id);
    case PacketId::IDResourcePacksInfo: return decodeAs<ResourcePacksInfo>(r, id);
    case PacketId::IDResourcePackStack: return decodeAs<ResourcePackStack>(r, id);
    case PacketId::IDResourcePackDataInfo: return decodeAs<ResourcePackDataInfo>(r, id);
    case PacketId::IDResourcePackChunkData: return decodeAs<ResourcePackChunkData>(r, id);
    case PacketId::IDStartGame: return decodeAs<StartGame>(r, id);
    case PacketId::IDLevelChunk: return decodeAs<LevelChunk>(r, id);
    case PacketId::IDSubChunk: return decodeAs<SubChunk>(r, id);
    case PacketId::IDUpdateBlock: return decodeAs<UpdateBlock>(r, id);
    case PacketId::IDUpdateSubChunkBlocks: return decodeAs<UpdateSubChunkBlocks>(r, id);
    case PacketId::IDChunkRadiusUpdated: return decodeAs<ChunkRadiusUpdated>(r, id);
    case PacketId::IDNetworkChunkPublisherUpdate: return decodeAs<NetworkChunkPublisherUpdate>(r, id);
    case PacketId::IDBiomeDefinitionList: return decodeAs<BiomeDefinitionList>(r, id);
    case PacketId::IDSetSpawnPosition: return decodeAs<SetSpawnPosition>(r, id);
    case PacketId::IDSetPlayerGameType: return decodeAs<SetPlayerGameType>(r, id);
    case PacketId::IDSetHealth: return decodeAs<SetHealth>(r, id);
    case PacketId::IDSetTime: return decodeAs<SetTime>(r, id);
    case PacketId::IDSetDifficulty: return decodeAs<SetDifficulty>(r, id);
    case PacketId::IDGameRulesChanged: return decodeAs<GameRulesChanged>(r, id);
    case PacketId::IDAddPlayer: return decodeAs<AddPlayer>(r, id);
    case PacketId::IDAddActor: return decodeAs<AddActor>(r, id);
    case PacketId::IDRemoveActor: return decodeAs<RemoveActor>(r, id);
    case PacketId::IDMovePlayer: return decodeAs<MovePlayer>(r, id);
    case PacketId::IDSetActorData: return decodeAs<SetActorData>(r, id);
    case PacketId::IDSetActorMotion: return decodeAs<SetActorMotion>(r, id);
    case PacketId::IDAnimate: return decodeAs<Animate>(r, id);
    case PacketId::IDPlayerList: return decodeAs<PlayerList>(r, id);
    case PacketId::IDAdventureSettings: return decodeAs<AdventureSettings>(r, id);
    case PacketId::IDRespawn: return decodeAs<Respawn>(r, id);
    case PacketId::IDChangeDimension: return decodeAs<ChangeDimension>(r, id);
    case PacketId::IDInventoryContent: return decodeAs<InventoryContent>(r, id);
    case PacketId::IDInventorySlot: return decodeAs<InventorySlot>(r, id);
    case PacketId::IDInventoryTransaction: return decodeAs<InventoryTransaction>(r, id);
    case PacketId::IDPlayerAction: return decodeAs<PlayerAction>(r, id);
    case PacketId::IDInteract: return decodeAs<Interact>(r, id);
    case PacketId::IDCreativeContent: return decodeAs<CreativeContent>(r, id);
    case PacketId::IDMobEquipment: return decodeAs<MobEquipment>(r, id);
    case PacketId::IDContainerOpen: return decodeAs<ContainerOpen>(r, id);
    case PacketId::IDContainerClose: return decodeAs<ContainerClose>(r, id);
    case PacketId::IDText: return decodeAs<Text>(r, id);
    case PacketId::IDLevelEvent: return decodeAs<LevelEvent>(r, id);
    case PacketId::IDTransfer: return decodeAs<Transfer>(r, id);
    case PacketId::IDToastRequest: return decodeAs<ToastRequest>(r, id);
    case PacketId::IDCommandRequest: return decodeAs<CommandRequest>(r, id);
    default: return nullptr; // Unknown/unhandled packet: safely ignored
    }
}

} // namespace obsidian::net
