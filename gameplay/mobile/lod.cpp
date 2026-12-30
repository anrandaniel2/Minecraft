// OBSIDIAN - LOD selection implementation.
#include "gameplay/mobile/lod.h"

namespace obsidian::gameplay::mobile {

LodLevel LodSelector::entity(float distance) const {
    if (distance < cfg_.fullDistance) return LodLevel::Full;
    if (distance < cfg_.mediumDistance) return LodLevel::Medium;
    if (distance < cfg_.lowDistance) return LodLevel::Low;
    return LodLevel::None;
}

LodLevel LodSelector::chunk(float distance) const {
    // Chunks use wider bands: chunk distances are in chunk units.
    if (distance < cfg_.fullDistance * 0.5f) return LodLevel::Full;
    if (distance < cfg_.mediumDistance * 0.5f) return LodLevel::Medium;
    if (distance < cfg_.lowDistance * 0.5f) return LodLevel::Low;
    return LodLevel::None;
}

uint32_t LodSelector::section_vertex_budget(LodLevel level, uint32_t fullBudget) {
    switch (level) {
        case LodLevel::Full: return fullBudget;
        case LodLevel::Medium: return fullBudget / 4;
        case LodLevel::Low: return fullBudget / 16;
        case LodLevel::None: return 0;
    }
    return 0;
}

bool LodSelector::render_particle(LodLevel level) {
    return level != LodLevel::None;
}

} // namespace obsidian::gameplay::mobile
