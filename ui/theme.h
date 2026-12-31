#pragma once

#include "engine/math.h"

#include <algorithm>

namespace obsidian::ui {

inline constexpr Color kBackground{23, 22, 21};
inline constexpr Color kPanel{39, 39, 38};
inline constexpr Color kPanelLight{55, 55, 53};
inline constexpr Color kNeutral{74, 74, 70};
inline constexpr Color kEdge{101, 101, 94};
inline constexpr Color kText{240, 240, 235};
inline constexpr Color kTextDim{174, 174, 165};
inline constexpr Color kAccent{111, 179, 31};
inline constexpr Color kAccentDark{70, 110, 20};
inline constexpr Color kDanger{190, 70, 60};
inline constexpr Color kOverlay{10, 10, 10, 180};

inline float interface_scale(int width, int height, int gui_scale_percent) {
    const auto fit = std::min(static_cast<float>(width) / 854.0f,
                              static_cast<float>(height) / 480.0f);
    return std::clamp(fit * gui_scale_percent / 100.0f, 0.45f, 2.5f);
}

} // namespace obsidian::ui
