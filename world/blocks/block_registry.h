// =============================================================================
// OBSIDIAN - Block registry (runtime id <-> BlockDef)
// =============================================================================
#pragma once

#include "world/blocks/block_def.h"
#include <unordered_map>
#include <vector>
#include <string>
#include <mutex>

namespace obsidian::world {

class BlockRegistry {
public:
    static BlockRegistry& instance();

    // Register a block under `name`, returning its assigned runtime id. Twice
    // registering the same name returns the existing id (idempotent).
    uint32_t registerBlock(const std::string& name, const BlockDef& def);

    // Lookups.
    uint32_t runtimeId(const std::string& name) const;
    const BlockDef* byId(uint32_t id) const;
    const BlockDef& byIdOrAir(uint32_t id) const;

    // Parse a raw "key=value,key2=value2" states string into a map (utility used
    // when applying server palettes).
    static std::unordered_map<std::string, std::string> parseStates(const std::string& raw);

    // Apply a server runtime palette (StartGame / UpdateBlockProperties). This
    // is additive: ids from the server supersede any default we guessed.
    void applyRuntimePalette(const std::vector<RuntimeBlock>& entries);

    // Populate the built-in default registry (common blocks). Idempotent.
    void loadDefaults();

    size_t size() const { return (size_t)nextId_; }

private:
    BlockRegistry() = default;
    BlockRegistry(const BlockRegistry&) = delete;
    BlockRegistry& operator=(const BlockRegistry&) = delete;

    std::vector<BlockDef> byId_;                     // dense: id -> def
    std::unordered_map<std::string, uint32_t> byName_; // name -> id
    uint32_t nextId_ = 0;
    mutable std::mutex mtx_;
};

} // namespace obsidian::world
