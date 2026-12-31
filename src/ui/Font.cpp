#include "ui/Font.h"

namespace obsidian::ui {

void pushQuad(UiFrame& frame, const Resources::Rect& uv, float x, float y, float w, float h,
              uint8_t r, uint8_t g, uint8_t b, uint8_t a, float vw, float vh) {
    if (w <= 0 || h <= 0 || vw <= 0 || vh <= 0) return;
    auto cx = [&](float px) { return px / vw * 2.0f - 1.0f; };
    auto cy = [&](float py) { return 1.0f - py / vh * 2.0f; };
    float x0 = cx(x), x1 = cx(x + w), y0 = cy(y), y1 = cy(y + h);
    UiVertex v[6] = {
        {x0, y0, uv.u0, uv.v0, r, g, b, a},
        {x1, y0, uv.u1, uv.v0, r, g, b, a},
        {x1, y1, uv.u1, uv.v1, r, g, b, a},
        {x0, y0, uv.u0, uv.v0, r, g, b, a},
        {x1, y1, uv.u1, uv.v1, r, g, b, a},
        {x0, y1, uv.u0, uv.v1, r, g, b, a}
    };
    frame.vertices.insert(frame.vertices.end(), v, v + 6);
}

void pushText(UiFrame& frame, const Resources& res, const std::string& text,
              float x, float y, float scale, uint32_t rgba, float vw, float vh, bool shadow) {
    float pen = x;
    float z = scale * 0.82f;
    uint8_t r = uint8_t((rgba >> 24) & 255), g = uint8_t((rgba >> 16) & 255);
    uint8_t b = uint8_t((rgba >> 8) & 255), a = uint8_t(rgba & 255);
    auto draw = [&](float ox, float oy, uint8_t sr, uint8_t sg, uint8_t sb, uint8_t sa) {
        float px = pen + ox;
        for (char c : text) {
            if (c == '\n') { px = pen; oy += res.lineHeight() * z; continue; }
            const Resources::Glyph* gl = res.glyph(c);
            if (gl) {
                float gx = px + float(gl->x0) * z;
                float gy = oy + float(gl->y0) * z;
                float gw = float(gl->x1 - gl->x0) * z;
                float gh = float(gl->y1 - gl->y0) * z;
                if (gw > 0 && gh > 0)
                    pushQuad(frame, {gl->u0, gl->v0, gl->u1, gl->v1}, gx, gy, gw, gh, sr, sg, sb, sa, vw, vh);
                px += gl->advance * z;
            } else px += 9.0f * z;
        }
    };
    if (shadow) draw(1.5f * scale, 1.5f * scale, 0, 0, 0, uint8_t(a * 0.75f));
    draw(0, 0, r, g, b, a);
}

} // namespace obsidian::ui
