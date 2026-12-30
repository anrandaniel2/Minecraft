// =============================================================================
// OBSIDIAN - Scalar math utilities
// =============================================================================
#pragma once

#include <cmath>
#include <cstdint>
#include <limits>

namespace obsidian::math {

constexpr float PI = 3.14159265358979323846f;
constexpr float DEG2RAD = PI / 180.0f;
constexpr float RAD2DEG = 180.0f / PI;

template <typename T> constexpr T clamp(T v, T lo, T hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

template <typename T> constexpr T lerp(T a, T b, float t) {
    return a + (b - a) * t;
}

template <typename T> constexpr T sign(T v) {
    return v < T(0) ? T(-1) : (v > T(0) ? T(1) : T(0));
}

inline bool approx_eq(float a, float b, float eps = 1e-4f) {
    return std::fabs(a - b) <= eps;
}

// Wrap an angle (radians) into [-PI, PI].
inline float wrap_angle(float a) {
    while (a > PI) a -= 2.0f * PI;
    while (a < -PI) a += 2.0f * PI;
    return a;
}

// Fast integer floor division that rounds toward negative infinity (needed for
// correct chunk coordinate math with negative coordinates).
inline int floor_div(int a, int b) {
    int q = a / b;
    int r = a % b;
    if ((r != 0) && ((r < 0) != (b < 0))) --q;
    return q;
}

inline int floor_mod(int a, int b) {
    int r = a % b;
    if ((r != 0) && ((r < 0) != (b < 0))) r += b;
    return r;
}

} // namespace obsidian::math
