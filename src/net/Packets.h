#pragma once
#include "core/Buffer.h"
#include "core/Math.h"
#include "core/Nbt.h"
#include "net/PacketIds.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <array>
#include <optional>

namespace obsidian::net {

enum class InputFlag : int32_t {
    Ascend = 0, Descend = 1, JumpDown = 3, SprintDown = 4, Jumping = 6,
    Sneaking = 8, SneakDown = 9, Up = 10, Down = 11, Left = 12, Right = 13,
    WantUp = 16, WantDown = 17, Sprinting = 20, StartSprinting = 26,
    StopSprinting = 27, StartSneaking = 28, StopSneaking = 29,
    StartSwimming = 30, StopSwimming = 31, PerformItemInteraction = 35,
    PerformBlockActions = 36, PerformItemStackRequest = 37,
    HandledTeleport = 38, HorizontalCollision = 52, VerticalCollision = 53
};

struct Packet {
    virtual ~Packet() = default;
    virtual PacketId id() const = 0;
    virtual void encode(Writer& w) const = 0;
    virtual void decode(Reader& r) = 0;
    virtual uint32_t protocolId() const { return static_cast<uint32_t>(id()); }
};

std::vector<uint8_t> serializePacket(const Packet& pk);
std::unique_ptr<Packet> deserializePacket(uint32_t id, const std::vector<uint8_t>& body);

// ---- Login / handshake ----
struct RequestNetworkSettings : Packet {
    int32_t clientProtocol = 2259;
    PacketId id() const override { return PacketId::IDRequestNetworkSettings; }
    void encode(Writer& w) const override { w.u32be(uint32_t(clientProtocol)); }
    void decode(Reader& r) override { clientProtocol = r.i32be(); }
};
struct NetworkSettings : Packet {
    uint16_t compressionThreshold = 256;
    uint16_t compressionAlgorithm = 0;
    bool clientThrottle = false;
    uint8_t throttleThreshold = 0;
    float throttleScalar = 0;
    uint8_t sctpRecoveryProfile = 0;
    PacketId id() const override { return PacketId::IDNetworkSettings; }
    void encode(Writer& w) const override {
        w.u16le(compressionThreshold); w.u16le(compressionAlgorithm); w.boolean(clientThrottle);
        w.u8(throttleThreshold); w.f32le(throttleScalar);
        if (w.data().size() < 13) w.u8(sctpRecoveryProfile);
    }
    void decode(Reader& r) override {
        compressionThreshold = r.u16le(); compressionAlgorithm = r.u16le();
        clientThrottle = r.boolean(); throttleThreshold = r.u8(); throttleScalar = r.f32le();
        if (r.remaining()) sctpRecoveryProfile = r.u8();
    }
};
struct Login : Packet {
    int32_t clientProtocol = 2259;
    std::vector<uint8_t> connectionRequest;
    PacketId id() const override { return PacketId::IDLogin; }
    void encode(Writer& w) const override { w.i32be(clientProtocol); w.bytes(connectionRequest); }
    void decode(Reader& r) override { clientProtocol = r.i32be(); connectionRequest = r.bytes(); }
};
struct PlayStatus : Packet {
    int32_t status = 0; // 0=login success, 1=login failed client, 2=login failed server, 3=player spawn, 4=player failed spawn
    PacketId id() const override { return PacketId::IDPlayStatus; }
    void encode(Writer& w) const override { w.i32be(status); }
    void decode(Reader& r) override { status = r.i32be(); }
};
struct ServerToClientHandshake : Packet {
    std::string jwt;
    PacketId id() const override { return PacketId::IDServerToClientHandshake; }
    void encode(Writer& w) const override { w.string(jwt); }
    void decode(Reader& r) override { jwt = r.string(); }
};
struct ClientToServerHandshake : Packet {
    PacketId id() const override { return PacketId::IDClientToServerHandshake; }
    void encode(Writer&) const override {}
    void decode(Reader&) override {}
};
struct Disconnect : Packet {
    int32_t reason = 0;
    bool hideScreen = false;
    std::string message;
    std::string filteredMessage;
    PacketId id() const override { return PacketId::IDDisconnect; }
    void encode(Writer& w) const override {
        w.vari32(reason); w.varu32(hideScreen ? 1 : 0);
        if (!hideScreen) { w.string(message); w.string(filteredMessage); }
    }
    void decode(Reader& r) override {
        reason = r.vari32(); hideScreen = r.varu32() != 0;
        if (!hideScreen) { message = r.string(); filteredMessage = r.string(); }
    }
};

// ---- Resource packs ----
struct ResourcePackInfo {
    std::string uuid, version, name;
    uint64_t size = 0;
    std::string encryptionKey, subName;
    bool premium = false;
    uint8_t type = 0;
};
struct ResourcePacksInfo : Packet {
    bool texturePackRequired = false, hasAddons = false, hasScripts = false, forceDisableVibrantVisuals = false;
    std::array<uint8_t, 16> worldTemplateUuid{};
    std::string worldTemplateVersion;
    std::vector<ResourcePackInfo> packs;
    PacketId id() const override { return PacketId::IDResourcePacksInfo; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct ResourcePackStackEntry {
    std::string uuid, version, name;
    std::string subName;
};
struct ResourcePackStack : Packet {
    bool texturePackRequired = false;
    std::vector<ResourcePackStackEntry> packs;
    std::string baseGameVersion;
    std::vector<std::pair<std::string, bool>> experiments;
    bool experimentsPreviouslyToggled = false;
    uint8_t editorPackTypes = 0;
    PacketId id() const override { return PacketId::IDResourcePackStack; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct ResourcePackClientResponse : Packet {
    uint32_t response = 3; // 0=cancel,1=downloading,2=downloadingfinished,3=resourcepackstackfinished
    std::vector<std::string> packsToDownload;
    PacketId id() const override { return PacketId::IDResourcePackClientResponse; }
    void encode(Writer& w) const override;
    void decode(Reader& r) override;
};
struct ResourcePackDataInfo : Packet {
    std::string uuid;
    uint32_t chunkSize = 0, chunkCount = 0;
    uint64_t size = 0;
    std::vector<uint8_t> hash;
    bool premium = false;
    uint8_t packType = 0;
    PacketId id() const override { return PacketId::IDResourcePackDataInfo; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct ResourcePackChunkData : Packet {
    std::string uuid;
    uint32_t chunkIndex = 0;
    uint64_t dataOffset = 0;
    std::vector<uint8_t> data;
    PacketId id() const override { return PacketId::IDResourcePackChunkData; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct ResourcePackChunkRequest : Packet {
    std::string uuid;
    int32_t chunkIndex = 0;
    PacketId id() const override { return PacketId::IDResourcePackChunkRequest; }
    void encode(Writer& w) const override { w.string(uuid); w.i32le(chunkIndex); }
    void decode(Reader& r) override { uuid = r.string(); chunkIndex = r.i32le(); }
};
struct ClientCacheStatus : Packet {
    bool enabled = false;
    PacketId id() const override { return PacketId::IDClientCacheStatus; }
    void encode(Writer& w) const override { w.boolean(enabled); }
    void decode(Reader& r) override { enabled = r.boolean(); }
};

// ---- StartGame / world ----
struct BlockDefinition {
    std::string name;
    nbt::Value states; // NBT compound of block state properties
};
struct PlayerMoveSettings {
    int32_t rewindHistorySize = 0;
    bool serverAuthoritativeBlockBreaking = false;
};
struct StartGame : Packet {
    int64_t entityUniqueId = 0, entityRuntimeId = 0;
    int32_t playerGameMode = 0;
    Vec3 playerPosition;
    float pitch = 0, yaw = 0;
    int64_t worldSeed = 0;
    int16_t spawnBiomeType = 0;
    std::string userDefinedBiomeName;
    int32_t dimension = 0, generator = 0, worldGameMode = 0;
    bool hardcore = false;
    int32_t difficulty = 0;
    IVec3 worldSpawn;
    bool achievementsDisabled = false;
    int32_t editorWorldType = 0;
    bool createdInEditor = false, exportedFromEditor = false;
    int8_t editorLevelMigrationVersion = 0;
    int32_t dayCycleLockTime = 0;
    uint32_t educationEditionOffer = 0;
    bool educationFeaturesEnabled = false;
    std::string educationProductId;
    float rainLevel = 0, lightningLevel = 0;
    bool confirmedPlatformLockedContent = false, multiplayerGame = true, lanBroadcastEnabled = false;
    int32_t xblBroadcastMode = 0, platformBroadcastMode = 0;
    bool commandsEnabled = true, texturePackRequired = false;
    std::vector<std::pair<std::string, nbt::Value>> gameRules;
    std::vector<std::pair<std::string, bool>> experiments;
    bool experimentsPreviouslyToggled = false, bonusChestEnabled = false, startWithMapEnabled = false;
    uint8_t playerPermissions = 0;
    int32_t serverChunkTickRadius = 8;
    bool hasLockedBehaviourPack = false, hasLockedTexturePack = false, fromLockedWorldTemplate = false;
    bool msaGamerTagsOnly = false, fromWorldTemplate = false, worldTemplateSettingsLocked = false;
    bool onlySpawnV1Villagers = false, personaDisabled = false, customSkinsDisabled = false, emoteChatMuted = false;
    std::string baseGameVersion;
    int32_t limitedWorldWidth = 0, limitedWorldDepth = 0;
    bool newNether = false;
    std::optional<bool> forceExperimentalGameplay;
    uint8_t chatRestrictionLevel = 0;
    bool disablePlayerInteractions = false;
    int32_t serverEditorConnectionPolicy = 0;
    bool allowAnonymousBlockDropsInEditorWorlds = false;
    std::string levelId, worldName, templateContentIdentity;
    bool trial = false;
    PlayerMoveSettings playerMovementSettings;
    int64_t time = 0;
    int32_t enchantmentSeed = 0;
    std::vector<BlockDefinition> blocks;
    std::string multiplayerCorrelationId;
    bool serverAuthoritativeInventory = false;
    std::string gameVersion;
    nbt::Value propertyData;
    uint64_t serverBlockStateChecksum = 0;
    std::array<uint8_t, 16> worldTemplateId{};
    bool clientSideGeneration = false, useBlockNetworkIdHashes = false, serverAuthoritativeSound = false;
    std::string serverId, scenarioId, worldId, ownerId;
    PacketId id() const override { return PacketId::IDStartGame; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct LevelChunk : Packet {
    IVec2 position;
    int32_t dimension = 0;
    uint32_t subChunkCount = 0;
    std::optional<int32_t> subChunkLimit;
    bool cacheEnabled = false;
    std::vector<uint64_t> blobHashes;
    std::vector<uint8_t> payload;
    bool clientBiomeUpdate = false;
    PacketId id() const override { return PacketId::IDLevelChunk; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct SubChunkEntry {
    int8_t offsetX = 0, offsetY = 0, offsetZ = 0;
    uint8_t result = 0; // 1=Success, 6=SuccessAllAir, 2..5 = error
    std::vector<uint8_t> payload;
    uint8_t heightMapType = 0, renderHeightMapType = 0;
    bool blobHashPresent = false;
    uint64_t blobHash = 0;
};
struct SubChunk : Packet {
    bool cacheEnabled = false;
    int32_t dimension = 0;
    IVec3 position; // x, absolute y subchunk index, z
    std::vector<SubChunkEntry> entries;
    PacketId id() const override { return PacketId::IDSubChunk; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct SubChunkRequest : Packet {
    int32_t dimension = 0;
    std::vector<IVec3> offsets;
    IVec3 position;
    PacketId id() const override { return PacketId::IDSubChunkRequest; }
    void encode(Writer& w) const override;
    void decode(Reader& r) override;
};
struct UpdateBlock : Packet {
    IVec3 position;
    uint32_t newBlockRuntimeId = 0, flags = 0, layer = 0;
    PacketId id() const override { return PacketId::IDUpdateBlock; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct UpdateSubChunkBlocksEntry {
    IVec3 position;
    uint32_t blockRuntimeId = 0, flags = 0;
};
struct UpdateSubChunkBlocks : Packet {
    IVec3 position;
    std::vector<UpdateSubChunkBlocksEntry> blocks, extra;
    PacketId id() const override { return PacketId::IDUpdateSubChunkBlocks; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct RequestChunkRadius : Packet {
    int32_t chunkRadius = 8;
    uint8_t maxChunkRadius = 0;
    PacketId id() const override { return PacketId::IDRequestChunkRadius; }
    void encode(Writer& w) const override { w.vari32(chunkRadius); w.u8(maxChunkRadius); }
    void decode(Reader& r) override { chunkRadius = r.vari32(); maxChunkRadius = r.u8(); }
};
struct ChunkRadiusUpdated : Packet {
    int32_t chunkRadius = 8;
    PacketId id() const override { return PacketId::IDChunkRadiusUpdated; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override { chunkRadius = r.vari32(); }
};
struct NetworkChunkPublisherUpdate : Packet {
    IVec3 position;
    uint32_t radius = 0;
    std::vector<IVec2> savedChunks;
    PacketId id() const override { return PacketId::IDNetworkChunkPublisherUpdate; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct BiomeDefinitionList : Packet {
    nbt::Value biomes;
    PacketId id() const override { return PacketId::IDBiomeDefinitionList; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct TickSync : Packet {
    uint64_t clientRequestTimestamp = 0, serverReceptionTimestamp = 0;
    PacketId id() const override { return static_cast<PacketId>(0); }
    void encode(Writer& w) const override { w.u64le(clientRequestTimestamp); w.u64le(serverReceptionTimestamp); }
    void decode(Reader& r) override { clientRequestTimestamp = r.u64le(); serverReceptionTimestamp = r.u64le(); }
};
struct SetSpawnPosition : Packet {
    int32_t spawnType = 0;
    IVec3 position;
    int32_t dimension = 0;
    IVec3 requestedPosition;
    PacketId id() const override { return PacketId::IDSetSpawnPosition; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct SetPlayerGameType : Packet {
    int32_t gameType = 0;
    PacketId id() const override { return PacketId::IDSetPlayerGameType; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override { gameType = r.vari32(); }
};
struct SetHealth : Packet {
    int32_t health = 20;
    PacketId id() const override { return PacketId::IDSetHealth; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override { health = r.vari32(); }
};
struct SetTime : Packet {
    int32_t time = 0;
    PacketId id() const override { return PacketId::IDSetTime; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override { time = r.i32le(); }
};
struct SetDifficulty : Packet {
    uint32_t difficulty = 0;
    PacketId id() const override { return PacketId::IDSetDifficulty; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override { difficulty = r.varu32(); }
};
struct GameRulesChanged : Packet {
    std::vector<std::pair<std::string, nbt::Value>> rules;
    PacketId id() const override { return PacketId::IDGameRulesChanged; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};

// ---- Entities / actors ----
struct EntityDataEntry {
    uint32_t key = 0;
    uint32_t type = 0;
    nbt::Value value;
};
struct AddPlayer : Packet {
    std::array<uint8_t, 16> uuid{};
    std::string username;
    uint64_t entityRuntimeId = 0;
    std::string platformChatId;
    Vec3 position, velocity;
    float pitch = 0, yaw = 0, headYaw = 0;
    std::vector<uint8_t> equipment; // serialized ItemStacks
    std::vector<EntityDataEntry> metadata;
    PacketId id() const override { return PacketId::IDAddPlayer; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct AddActor : Packet {
    uint64_t entityRuntimeId = 0;
    uint64_t entityUniqueId = 0;
    std::string entityType;
    Vec3 position, velocity;
    float pitch = 0, yaw = 0, headYaw = 0;
    std::vector<EntityDataEntry> metadata;
    std::vector<uint8_t> equipment;
    PacketId id() const override { return PacketId::IDAddActor; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct RemoveActor : Packet {
    uint64_t entityRuntimeId = 0;
    PacketId id() const override { return PacketId::IDRemoveActor; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override { entityRuntimeId = r.varu64(); }
};
struct MovePlayer : Packet {
    uint64_t entityRuntimeId = 0;
    Vec3 position;
    float pitch = 0, yaw = 0, headYaw = 0;
    uint8_t mode = 0;
    bool onGround = false;
    uint64_t riddenEntityRuntimeId = 0;
    uint64_t tick = 0;
    PacketId id() const override { return PacketId::IDMovePlayer; }
    void encode(Writer& w) const override;
    void decode(Reader& r) override;
};
struct SetActorData : Packet {
    uint64_t entityRuntimeId = 0;
    std::vector<EntityDataEntry> metadata;
    uint64_t tick = 0;
    PacketId id() const override { return PacketId::IDSetActorData; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct SetActorMotion : Packet {
    uint64_t entityRuntimeId = 0;
    Vec3 velocity;
    uint64_t tick = 0;
    PacketId id() const override { return PacketId::IDSetActorMotion; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct Animate : Packet {
    uint32_t animation = 0;
    uint64_t entityRuntimeId = 0;
    float blendSpeed = 0;
    PacketId id() const override { return PacketId::IDAnimate; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct PlayerList : Packet {
    enum class Action : uint8_t { Add = 0, Remove = 1 };
    Action action = Action::Add;
    struct Entry {
        std::array<uint8_t, 16> uuid{};
        uint64_t entityUniqueId = 0;
        std::string username, xuid, platformChatId, title;
        int32_t buildPlatform = 0;
    };
    std::vector<Entry> entries;
    PacketId id() const override { return PacketId::IDPlayerList; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct AdventureSettings : Packet {
    uint64_t flags = 0, flags2 = 0;
    uint32_t commandPermission = 0, flags3 = 0, playerPermission = 0;
    int32_t customFlags = 0;
    uint64_t entityUniqueId = 0;
    PacketId id() const override { return PacketId::IDAdventureSettings; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct Respawn : Packet {
    Vec3 position;
    float state = 0;
    int32_t entityRuntimeId = 0;
    PacketId id() const override { return PacketId::IDRespawn; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct ChangeDimension : Packet {
    int32_t dimension = 0;
    Vec3 position;
    bool respawn = false;
    int32_t loadingScreenId = 0;
    PacketId id() const override { return PacketId::IDChangeDimension; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};

// ---- Input / inventory / interaction ----
struct ItemStack {
    int32_t networkId = 0;
    uint16_t count = 0;
    uint32_t metadataValue = 0;
    int32_t blockRuntimeId = 0;
    std::vector<uint8_t> extra; // user data (NBT / components)
};
ItemStack readItemStack(Reader& r);
void writeItemStack(Writer& w, const ItemStack& item);

struct InventoryAction {
    uint32_t sourceType = 0;
    bool hasWindowId = false; int8_t windowId = 0;
    bool hasSourceFlags = false; uint32_t sourceFlags = 0;
    uint32_t inventorySlot = 0;
    ItemStack oldItem, newItem;
};
struct UseItemTransactionData {
    int32_t actionType = 0;
    uint8_t triggerType = 0;
    IVec3 blockPosition{0, 0, 0};
    uint8_t blockFace = 0;
    int32_t hotBarSlot = 0;
    uint8_t hand = 0;
    ItemStack heldItem;
    Vec3 position, clickedPosition;
    uint32_t blockRuntimeId = 0;
    uint8_t clientPrediction = 0;
    uint8_t clientCooldownState = 0;
};
struct InventoryTransaction : Packet {
    int32_t legacyRequestId = 0;
    bool hasLegacy = false;
    std::vector<uint8_t> legacySetItemSlots;
    int32_t transactionType = 0; // 0 normal, 1 mismatch, 2 use-item, 3 use-on-entity, 4 release-item
    std::vector<InventoryAction> actions;
    UseItemTransactionData useItem;
    PacketId id() const override { return PacketId::IDInventoryTransaction; }
    void encode(Writer& w) const override;
    void decode(Reader& r) override;
};
struct PlayerAuthInput : Packet {
    float pitch = 0, yaw = 0;
    Vec3 position;
    Vec2 moveVector;
    float headYaw = 0;
    std::vector<int32_t> inputFlags;
    uint32_t inputMode = 1, playMode = 0;
    int32_t interactionModel = 0;
    float interactPitch = 0, interactYaw = 0;
    uint64_t tick = 0;
    Vec3 delta;
    Vec2 analogueMoveVector, rawMoveVector;
    Vec3 cameraOrientation;
    void setFlag(InputFlag f, bool on);
    PacketId id() const override { return PacketId::IDPlayerAuthInput; }
    void encode(Writer& w) const override;
    void decode(Reader& r) override;
};
struct InventoryContent : Packet {
    uint32_t windowId = 0;
    std::vector<ItemStack> contents;
    uint32_t containerId = 0;
    PacketId id() const override { return PacketId::IDInventoryContent; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct InventorySlot : Packet {
    uint32_t windowId = 0, slot = 0;
    ItemStack item;
    uint32_t containerId = 0;
    PacketId id() const override { return PacketId::IDInventorySlot; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct CreativeContent : Packet {
    std::vector<ItemStack> items;
    PacketId id() const override { return PacketId::IDCreativeContent; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct MobEquipment : Packet {
    uint64_t entityRuntimeId = 0;
    ItemStack item;
    uint8_t inventorySlot = 0, hotbarSlot = 0, windowId = 0;
    PacketId id() const override { return PacketId::IDMobEquipment; }
    void encode(Writer& w) const override;
    void decode(Reader& r) override;
};
struct ContainerOpen : Packet {
    uint8_t windowId = 0, windowType = 0;
    IVec3 position;
    uint64_t containerEntityUniqueId = 0;
    PacketId id() const override { return PacketId::IDContainerOpen; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct ContainerClose : Packet {
    uint8_t windowId = 0;
    bool serverSide = false;
    PacketId id() const override { return PacketId::IDContainerClose; }
    void encode(Writer& w) const override { w.u8(windowId); w.boolean(serverSide); }
    void decode(Reader& r) override { windowId = r.u8(); serverSide = r.boolean(); }
};
struct PlayerAction : Packet {
    int32_t actionType = 0; // 0=start break,1=abort break,2=stop break,3=get updated block,4=start placing,5=start using item
    IVec3 blockPosition;
    IVec3 resultPosition;
    int32_t face = 0;
    uint64_t entityRuntimeId = 0;
    PacketId id() const override { return PacketId::IDPlayerAction; }
    void encode(Writer& w) const override;
    void decode(Reader& r) override;
};
struct Interact : Packet {
    uint8_t interactType = 0; // 0=use,1=click,2=break,3=open inventory
    uint64_t entityRuntimeId = 0;
    IVec3 position;
    int32_t face = 0;
    PacketId id() const override { return PacketId::IDInteract; }
    void encode(Writer& w) const override;
    void decode(Reader& r) override;
};
struct Text : Packet {
    uint8_t type = 0; // 0=chat, 1=command, 2=translation, ...
    std::string message;
    std::array<uint8_t, 16> senderUuid{};
    std::string sourceName, sourceXuid, platformChatId;
    int32_t eventTextColor = 0;
    std::string commandName, filteredMessage;
    uint8_t chatType = 0;
    PacketId id() const override { return PacketId::IDText; }
    void encode(Writer& w) const override;
    void decode(Reader& r) override;
};
struct LevelEvent : Packet {
    int32_t eventId = 0;
    Vec3 position;
    int32_t eventData = 0;
    PacketId id() const override { return PacketId::IDLevelEvent; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};
struct Transfer : Packet {
    std::string address;
    uint16_t port = 19132;
    PacketId id() const override { return PacketId::IDTransfer; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override { address = r.string(); port = r.u16le(); }
};
struct ToastRequest : Packet {
    std::string title, message;
    PacketId id() const override { return PacketId::IDToastRequest; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override { title = r.string(); message = r.string(); }
};
struct CommandRequest : Packet {
    std::string command;
    uint32_t origin = 0;
    std::string commandBlockName;
    bool requiresCmdBlockExecution = false;
    uint64_t entityRuntimeId = 0;
    uint32_t type = 0, eventOffset = 0;
    PacketId id() const override { return PacketId::IDCommandRequest; }
    void encode(Writer&) const override {}
    void decode(Reader& r) override;
};

// Low-level entity metadata reader (protocol EntityMetadata)
std::vector<EntityDataEntry> readEntityMetadata(Reader& r);
uint32_t readEntityDataType(Reader& r, nbt::Value& value);

} // namespace obsidian::net
