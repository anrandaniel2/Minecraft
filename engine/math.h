#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace obsidian {

constexpr float kPi = 3.14159265358979323846f;

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
    constexpr Vec2() = default;
    constexpr Vec2(float x_value, float y_value) : x(x_value), y(y_value) {}
};

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    constexpr Vec3() = default;
    constexpr Vec3(float x_value, float y_value, float z_value)
        : x(x_value), y(y_value), z(z_value) {}
    Vec3 operator+(const Vec3& other) const { return {x + other.x, y + other.y, z + other.z}; }
    Vec3 operator-(const Vec3& other) const { return {x - other.x, y - other.y, z - other.z}; }
    Vec3 operator*(float scalar) const { return {x * scalar, y * scalar, z * scalar}; }
    Vec3 operator/(float scalar) const { return {x / scalar, y / scalar, z / scalar}; }
    Vec3& operator+=(const Vec3& other) { x += other.x; y += other.y; z += other.z; return *this; }
    Vec3& operator-=(const Vec3& other) { x -= other.x; y -= other.y; z -= other.z; return *this; }
};

inline Vec3 operator*(float scalar, const Vec3& value) { return value * scalar; }
inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(const Vec3& value) { return std::sqrt(dot(value, value)); }
inline Vec3 normalize(const Vec3& value) {
    const float magnitude = length(value);
    return magnitude > 0.000001f ? value / magnitude : Vec3{};
}
inline float clamp(float value, float low, float high) { return std::clamp(value, low, high); }
inline float lerp(float a, float b, float amount) { return a + (b - a) * amount; }
inline float degrees(float radians) { return radians * 180.0f / kPi; }
inline float radians(float degrees_value) { return degrees_value * kPi / 180.0f; }

struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    constexpr Rect() = default;
    constexpr Rect(float x_value, float y_value, float width_value, float height_value)
        : x(x_value), y(y_value), width(width_value), height(height_value) {}
    bool contains(float px, float py) const {
        return px >= x && py >= y && px < x + width && py < y + height;
    }
    float right() const { return x + width; }
    float bottom() const { return y + height; }
};

struct Color {
    std::uint8_t r = 255;
    std::uint8_t g = 255;
    std::uint8_t b = 255;
    std::uint8_t a = 255;
    constexpr Color() = default;
    constexpr Color(std::uint8_t red, std::uint8_t green, std::uint8_t blue,
                    std::uint8_t alpha = 255)
        : r(red), g(green), b(blue), a(alpha) {}
    static constexpr Color rgb(std::uint8_t red, std::uint8_t green, std::uint8_t blue) {
        return {red, green, blue, 255};
    }
};

inline Color mix(Color a, Color b, float amount) {
    amount = clamp(amount, 0.0f, 1.0f);
    const auto channel = [amount](std::uint8_t x, std::uint8_t y) {
        return static_cast<std::uint8_t>(std::lround(lerp(x, y, amount)));
    };
    return {channel(a.r, b.r), channel(a.g, b.g), channel(a.b, b.b), channel(a.a, b.a)};
}

} // namespace obsidian
