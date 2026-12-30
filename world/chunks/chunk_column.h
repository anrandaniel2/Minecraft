// =============================================================================
// OBSIDIAN - Chunk column (full vertical stack of sections + heightmap)
// =============================================================================
#pragma once

#include "world/chunks/chunk_section.h"
#include "world/chunks/block_coords.h"
#include <array>
#include <vector>
#include <cstdint>

namespace obsidian::world {

enum class ChunkResidency : uint8_t {
    Absent = 0,    // not requested / not present
    Requested,     // decode queued
    Resident,      // decoded, blocks available (not yet meshed)
    Meshed,        // terrain mesh published
    Unloading,     // scheduled to be dropped
};

// A 16x16 column spanning the configured vertical range of sections.
class ChunkColumn {
public:
    ChunkColumn() : sections_(SECTION_COUNT) {
        for (int i = 0; i < SECTION_COUNT; ++i) sections_[i].set_index(i);
        heightmap_.fill(0);
    }

    ChunkPos pos() const { return pos_; }
    void set_pos(ChunkPos p) { pos_ = p; }

    ChunkResidency residency() const { return residency_; }
    void set_residency(ChunkResidency r) { residency_ = r; }
    uint64_t last_access() const { return last_access_; }
    void touch(uint64_t now_ms) { last_access_ = now_ms; }

    const ChunkSection& section(int idx) const { return sections_[idx]; }
    ChunkSection& section(int idx) { return sections_[idx]; }
    int section_count() const { return (int)sections_.size(); }

    // --- World-coordinate accessors -----------------------------------------
    uint32_t block_at(int wx, int wy, int wz) const {
        int sy = world_y_to_section(wy);
        if (sy < 0 || sy >= SECTION_COUNT) return 0; // air outside range
        int ly = world_to_local(wy);
        int lx = world_to_local(wx);
        int lz = world_to_local(wz);
        return sections_[sy].block((uint32_t)lx, (uint32_t)ly, (uint32_t)lz);
    }
    void set_block_at(int wx, int wy, int wz, uint32_t runtimeId) {
        int sy = world_y_to_section(wy);
        if (sy < 0 || sy >= SECTION_COUNT) return;
        int ly = world_to_local(wy);
        int lx = world_to_local(wx);
        int lz = world_to_local(wz);
        sections_[sy].set_block((uint32_t)lx, (uint32_t)ly, (uint32_t)lz, runtimeId);
        update_height(lx, lz, sy, ly, runtimeId);
    }

    uint8_t block_light_at(int wx, int wy, int wz) const {
        int sy = world_y_to_section(wy);
        if (sy < 0 || sy >= SECTION_COUNT) return 0;
        int lx = world_to_local(wx), ly = world_to_local(wy), lz = world_to_local(wz);
        return sections_[sy].block_light((uint32_t)lx, (uint32_t)ly, (uint32_t)lz);
    }
    uint8_t sky_light_at(int wx, int wy, int wz) const {
        int sy = world_y_to_section(wy);
        if (sy < 0 || sy >= SECTION_COUNT) return 15;
        int lx = world_to_local(wx), ly = world_to_local(wy), lz = world_to_local(wz);
        return sections_[sy].sky_light((uint32_t)lx, (uint32_t)ly, (uint32_t)lz);
    }

    uint32_t biome_at(int wx, int wy, int wz) const {
        int sy = world_y_to_section(wy);
        if (sy < 0 || sy >= SECTION_COUNT) return 0;
        int lx = world_to_local(wx), ly = world_to_local(wy), lz = world_to_local(wz);
        return sections_[sy].biome((uint32_t)lx, (uint32_t)ly, (uint32_t)lz);
    }

    // World-coordinate setters (for lighting / biome injection).
    void set_block_light_at(int wx, int wy, int wz, uint8_t v) {
        int sy = world_y_to_section(wy);
        if (sy < 0 || sy >= SECTION_COUNT) return;
        int lx = world_to_local(wx), ly = world_to_local(wy), lz = world_to_local(wz);
        sections_[sy].set_block_light((uint32_t)lx, (uint32_t)ly, (uint32_t)lz, v);
    }
    void set_sky_light_at(int wx, int wy, int wz, uint8_t v) {
        int sy = world_y_to_section(wy);
        if (sy < 0 || sy >= SECTION_COUNT) return;
        int lx = world_to_local(wx), ly = world_to_local(wy), lz = world_to_local(wz);
        sections_[sy].set_sky_light((uint32_t)lx, (uint32_t)ly, (uint32_t)lz, v);
    }
    void set_biome_at(int wx, int wy, int wz, uint32_t biomeId) {
        int sy = world_y_to_section(wy);
        if (sy < 0 || sy >= SECTION_COUNT) return;
        int lx = world_to_local(wx), ly = world_to_local(wy), lz = world_to_local(wz);
        sections_[sy].set_biome((uint32_t)lx, (uint32_t)ly, (uint32_t)lz, biomeId);
    }

    // Per-column heightmap: world Y of the highest non-air, non-liquid block.
    uint8_t height_at(int lx, int lz) const { return heightmap_[(lz << 4) | lx]; }

    // Recompute the heightmap from scratch (used after bulk decode).
    void rebuild_heightmap() {
        heightmap_.fill(0);
        for (int s = SECTION_COUNT - 1; s >= 0; --s) {
            for (int ly = 15; ly >= 0; --ly) {
                bool any = false;
                for (int lx = 0; lx < 16 && !any; ++lx)
                    for (int lz = 0; lz < 16 && !any; ++lz) {
                        uint32_t rid = sections_[s].block((uint32_t)lx, (uint32_t)ly, (uint32_t)lz);
                        const BlockDef* d = BlockRegistry::instance().byId(rid);
                        if (d && !d->air && !d->liquid) {
                            int worldY = section_to_world_y(s) + ly;
                            for (int cx = 0; cx < 16; ++cx)
                                for (int cz = 0; cz < 16; ++cz)
                                    if (heightmap_[(cz << 4) | cx] < (uint8_t)worldY)
                                        heightmap_[(cz << 4) | cx] = (uint8_t)worldY;
                            any = true;
                        }
                    }
                if (any) break;
            }
        }
    }

private:
    void update_height(int lx, int lz, int sy, int ly, uint32_t rid) {
        const BlockDef* d = BlockRegistry::instance().byId(rid);
        bool solid = d && !d->air && !d->liquid;
        int worldY = section_to_world_y(sy) + ly;
        uint8_t h = heightmap_[(lz << 4) | lx];
        if (solid) {
            if (worldY > (int)h) heightmap_[(lz << 4) | lx] = (uint8_t)worldY;
        }
        // Removing the top block is corrected by rebuild_heightmap() after edits.
    }

    ChunkPos pos_{};
    std::vector<ChunkSection> sections_;
    std::array<uint8_t, 256> heightmap_{};
    ChunkResidency residency_ = ChunkResidency::Absent;
    uint64_t last_access_ = 0;
};

} // namespace obsidian::world
