// =============================================================================
// OBSIDIAN - Vector math (vec2/3/4)
// =============================================================================
#pragma once

#include <cmath>
#include <algorithm>
#include <ostream>

namespace obsidian::math {

template <typename T> struct Vec2 {
    T x = T(0), y = T(0);
    Vec2() = default;
    constexpr Vec2(T x_, T y_) : x(x_), y(y_) {}
    constexpr Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    constexpr Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    constexpr Vec2 operator*(T s) const { return {x * s, y * s}; }
    constexpr Vec2 operator/(T s) const { return {x / s, y / s}; }
    constexpr Vec2 operator-() const { return {-x, -y}; }
    Vec2& operator+=(const Vec2& o) { x += o.x; y += o.y; return *this; }
    Vec2& operator-=(const Vec2& o) { x -= o.x; y -= o.y; return *this; }
    Vec2& operator*=(T s) { x *= s; y *= s; return *this; }
    constexpr bool operator==(const Vec2& o) const { return x == o.x && y == o.y; }
    constexpr T dot(const Vec2& o) const { return x * o.x + y * o.y; }
    T length() const { return std::sqrt(x * x + y * y); }
    Vec2 normalized() const { T l = length(); return l > T(0) ? (*this / l) : Vec2{}; }
};

template <typename T> struct Vec3 {
    T x = T(0), y = T(0), z = T(0);
    Vec3() = default;
    constexpr Vec3(T x_, T y_, T z_) : x(x_), y(y_), z(z_) {}
    constexpr Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    constexpr Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    constexpr Vec3 operator*(T s) const { return {x * s, y * s, z * s}; }
    constexpr Vec3 operator/(T s) const { return {x / s, y / s, z / s}; }
    constexpr Vec3 operator-() const { return {-x, -y, -z}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(T s) { x *= s; y *= s; z *= s; return *this; }
    constexpr bool operator==(const Vec3& o) const { return x == o.x && y == o.y && z == o.z; }
    constexpr Vec3 cross(const Vec3& o) const {
        return {y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x};
    }
    constexpr T dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
    T length() const { return std::sqrt(x * x + y * y + z * z); }
    Vec3 normalized() const { T l = length(); return l > T(0) ? (*this / l) : Vec3{}; }
    // Component-wise floor (used for block coords from world-space positions).
    constexpr Vec3 floor() const {
        return {std::floor(x), std::floor(y), std::floor(z)};
    }
};

template <typename T> struct Vec4 {
    T x = T(0), y = T(0), z = T(0), w = T(0);
    Vec4() = default;
    constexpr Vec4(T x_, T y_, T z_, T w_) : x(x_), y(y_), z(z_), w(w_) {}
    constexpr Vec4 operator+(const Vec4& o) const { return {x + o.x, y + o.y, z + o.z, w + o.w}; }
    constexpr Vec4 operator*(T s) const { return {x * s, y * s, z * s, w * s}; }
    constexpr bool operator==(const Vec4& o) const {
        return x == o.x && y == o.y && z == o.z && w == o.w;
    }
};

using vec2 = Vec2<float>;
using vec3 = Vec3<float>;
using vec4 = Vec4<float>;
using dvec3 = Vec3<double>;

template <typename T> constexpr Vec3<T> operator*(T s, const Vec3<T>& v) { return v * s; }

template <typename T> inline std::ostream& operator<<(std::ostream& os, const Vec2<T>& v) {
    return os << "vec2(" << v.x << "," << v.y << ")";
}
template <typename T> inline std::ostream& operator<<(std::ostream& os, const Vec3<T>& v) {
    return os << "vec3(" << v.x << "," << v.y << "," << v.z << ")";
}
template <typename T> inline std::ostream& operator<<(std::ostream& os, const Vec4<T>& v) {
    return os << "vec4(" << v.x << "," << v.y << "," << v.z << "," << v.w << ")";
}

} // namespace obsidian::math
