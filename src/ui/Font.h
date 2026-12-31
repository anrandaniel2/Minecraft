#pragma once
#include "ui/Resources.h"
#include <cstdint>
#include <string>

namespace obsidian::ui {

void pushQuad(UiFrame& frame, const Resources::Rect& uv, float x, float y, float w, float h,
              uint8_t r, uint8_t g, uint8_t b, uint8_t a, float vw, float vh);
void pushText(UiFrame& frame, const Resources& res, const std::string& text,
              float x, float y, float scale, uint32_t rgba, float vw, float vh, bool shadow = true);

} // namespace obsidian::ui
