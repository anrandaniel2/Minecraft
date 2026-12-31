#include "ui/Screens.h"
#include "ui/Font.h"

#include <algorithm>

namespace obsidian::ui {
namespace {

uint32_t rgb(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    return (uint32_t(r) << 24) | (uint32_t(g) << 16) | (uint32_t(b) << 8) | a;
}

void rect(ScreenContext& c, int widget, float x, float y, float w, float h, uint8_t a = 255) {
    pushQuad(c.frame, c.res.widget(widget), x, y, w, h, 255, 255, 255, a, c.w, c.h);
}

void text(ScreenContext& c, const std::string& s, float x, float y, float scale, uint32_t col, bool shadow = true) {
    pushText(c.frame, c.res, s, x, y, scale * c.scale, col, c.w, c.h, shadow);
}

} // namespace

void drawHud(ScreenContext& c) {
    float s = c.scale;
    auto& hud = c.ui.hud();
    float cx = c.w * 0.5f;
    // Crosshair
    rect(c, Resources::kCrosshair, cx - 8 * s, c.h * 0.5f - 8 * s, 16 * s, 16 * s, 200);

    // Hotbar: 9 slots centered near bottom
    float slot = 38 * s;
    float total = slot * 9;
    float hbX = cx - total * 0.5f;
    float hbY = c.h - slot - 12 * s;
    for (int i = 0; i < 9; ++i) {
        rect(c, i == hud.selectedSlot ? Resources::kSlotSelected : Resources::kSlot,
             hbX + i * slot, hbY, slot, slot);
        const auto& it = hud.hotbar[i];
        if (it.count > 0 && !it.name.empty()) {
            text(c, it.name.substr(0, 10), hbX + i * slot + 3 * s, hbY + slot - 15 * s, 0.45f, rgb(255, 255, 255));
            text(c, std::to_string(it.count), hbX + i * slot + 3 * s, hbY + 3 * s, 0.5f, rgb(255, 255, 160));
        }
    }
    // Health (10 hearts, 2 HP each) and hunger (10 shanks)
    for (int i = 0; i < 10; ++i) {
        float hp = hud.health - i * 2;
        rect(c, hp >= 1 ? Resources::kHeart : Resources::kHeartEmpty,
             hbX + i * 18 * s, hbY - 22 * s, 16 * s, 16 * s);
        float fd = hud.food - i * 2;
        rect(c, fd >= 1 ? Resources::kFood : Resources::kFoodEmpty,
             c.h - hbX - (i + 1) * 18 * s, hbY - 22 * s, 16 * s, 16 * s);
    }
    // XP bar
    rect(c, Resources::kWhite, hbX, hbY - 6 * s, total, 3 * s, 90);
    rect(c, Resources::kWhite, hbX, hbY - 6 * s, total * std::clamp(hud.xp, 0.0f, 1.0f), 3 * s, 255);

    // Debug overlay (F3)
    if (c.res.settings().showDebug) {
        float y = 8 * s;
        text(c, "OBSIDIAN 1.26.70 / protocol 2259", 8 * s, y, 0.65f, rgb(255, 255, 255)); y += 22 * s;
        text(c, hud.fpsText, 8 * s, y, 0.65f, rgb(160, 255, 160)); y += 22 * s;
        text(c, hud.positionText, 8 * s, y, 0.65f, rgb(220, 220, 255)); y += 22 * s;
        text(c, hud.serverText, 8 * s, y, 0.65f, rgb(255, 220, 160));
    }

    // Chat messages (last 8 lines)
    float chatY = c.h - slot - 62 * s - std::min<size_t>(8, c.ui.chat().size()) * 20 * s;
    size_t start = c.ui.chat().size() > 8 ? c.ui.chat().size() - 8 : 0;
    for (size_t i = start; i < c.ui.chat().size(); ++i) {
        const auto& line = c.ui.chat()[i];
        text(c, line.text, 10 * s, chatY + float(i - start) * 20 * s, 0.65f, line.color);
    }
    if (c.ui.screen() == Screen::Chat) {
        rect(c, Resources::kPanel, 6 * s, c.h - 62 * s, c.w - 12 * s, 40 * s, 230);
        text(c, "> " + c.ui.chatInput() + "_", 14 * s, c.h - 54 * s, 0.75f, rgb(255, 255, 255));
    }
    // Toasts
    if (!c.ui.toasts().empty()) {
        const auto& t = c.ui.toasts().back();
        float tw = c.res.measureText(t.text, 0.7f * s) + 24 * s;
        rect(c, Resources::kPanel, cx - tw * 0.5f, 20 * s, tw, 36 * s, 220);
        text(c, t.text, cx - tw * 0.5f + 12 * s, 28 * s, 0.7f, rgb(255, 230, 140));
    }
}

void drawInventory(ScreenContext& c) {
    float s = c.scale;
    float pw = 360 * s, ph = 320 * s;
    float x = (c.w - pw) * 0.5f, y = (c.h - ph) * 0.5f;
    rect(c, Resources::kPanel, x, y, pw, ph, 240);
    text(c, "Inventory", x + 14 * s, y + 10 * s, 0.9f, rgb(240, 240, 240));
    float slot = 34 * s;
    auto& inv = c.ui.hud().inventory;
    // 3 rows x 9 main inventory (indices 9..35)
    for (int i = 0; i < 27; ++i) {
        int idx = 9 + i;
        float sx = x + 14 * s + (i % 9) * slot;
        float sy = y + 130 * s + (i / 9) * slot;
        rect(c, Resources::kSlot, sx, sy, slot, slot);
        if (inv[idx].count > 0) text(c, inv[idx].name.substr(0, 7), sx + 2 * s, sy + 2 * s, 0.38f, rgb(255, 255, 255));
    }
    // Hotbar row (indices 0..8)
    for (int i = 0; i < 9; ++i) {
        float sx = x + 14 * s + i * slot;
        float sy = y + 244 * s;
        rect(c, i == c.ui.hud().selectedSlot ? Resources::kSlotSelected : Resources::kSlot, sx, sy, slot, slot);
        if (inv[i].count > 0) text(c, inv[i].name.substr(0, 7), sx + 2 * s, sy + 2 * s, 0.38f, rgb(255, 255, 255));
    }
    // 2x2 crafting grid
    for (int i = 0; i < 4; ++i)
        rect(c, Resources::kSlot, x + 230 * s + (i % 2) * slot, y + 44 * s + (i / 2) * slot, slot, slot);
    c.ui.drawButton(c.frame, x + pw - 90 * s, y + ph - 40 * s, 76 * s, 30 * s, "Done",
                    [] { UiAction a; a.type = ActionType::CloseInventory; return a; });
}

void drawTouchControls(ScreenContext& c) {
    if (!c.res.settings().touchControls) return;
    float s = c.scale;
    // Virtual joystick base and jump/sneak buttons (visual; input handled by platform layer)
    rect(c, Resources::kPanel, 24 * s, c.h - 180 * s, 110 * s, 110 * s, 110);
    text(c, "MOVE", 54 * s, c.h - 140 * s, 0.6f, rgb(255, 255, 255, 180));
    rect(c, Resources::kButton, c.w - 110 * s, c.h - 190 * s, 80 * s, 80 * s, 160);
    text(c, "JUMP", c.w - 98 * s, c.h - 160 * s, 0.6f, rgb(255, 255, 255, 200));
}

} // namespace obsidian::ui
