#pragma once
#include "ui/Ui.h"

namespace obsidian::ui {

struct ScreenContext {
    UiFrame& frame;
    Resources& res;
    Ui& ui;
    float w, h, scale;
};

void drawHud(ScreenContext& ctx);
void drawInventory(ScreenContext& ctx);
void drawTouchControls(ScreenContext& ctx);

} // namespace obsidian::ui
