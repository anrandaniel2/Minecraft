#pragma once
// In-game HUD model: crosshair, hotbar (9 slots with selection), health
// and hunger counters as text (glyph rendering is a backend concern),
// plus the debug overlay line. Built with the same widget tree the
// screens use, so layout/input behave identically in and out of menus.
#include <memory>
#include <string>

#include "../gameplay/inventory.hpp"
#include "ui.hpp"

namespace obsidian {

struct HudState {
    float health = 20.0f;
    float max_health = 20.0f;
    int32_t food = 20;
    bool debug_overlay = false;
    double fps = 0.0;
    int32_t x = 0, y = 0, z = 0;
};

// Builds the HUD widget tree for a 1280x720-style reference surface; the
// caller re-layouts it to the real surface size each resize.
std::unique_ptr<Widget> build_hud(const Inventory& inventory, const HudState& state);

} // namespace obsidian
