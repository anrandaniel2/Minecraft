#pragma once
// Obsidian engine core math. Independent implementation.
//
// Movement/look constants and conventions follow the reference behaviour
// documented in docs/CINNABAR_REFERENCE.md (degree-based yaw/pitch, f32
// rounding per simulation tick, sine-table look vectors).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>

namespace obsidian {

struct Vec3 {
    double x = 0.0, y = 0.0, z = 0.0;
    constexpr Vec3() = default;
    constexpr Vec3(double x_, double y_, double z_) : x(x_), y(y_), z(z_) {}
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator-() const { return {-x, -y, -z}; }
    Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }
    Vec3 operator/(double s) const { return {x / s, y / s, z / s}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(double s) { x *= s; y *= s; z *= s; return *this; }
    bool operator==(const Vec3& o) const { return x == o.x && y == o.y && z == o.z; }
    double operator[](int axis) const { return axis == 0 ? x : (axis == 1 ? y : z); }
    double& operator[](int axis) { return axis == 0 ? x : (axis == 1 ? y : z); }
    double length_squared() const { return x * x + y * y + z * z; }
    double length() const { return std::sqrt(length_squared()); }
    double horizontal_length() const { return std::sqrt(x * x + z * z); }
    bool is_finite() const { return std::isfinite(x) && std::isfinite(y) && std::isfinite(z); }
    // Wire-precision rounding: the reference simulation rounds retained
    // position/velocity through f32 each tick.
    Vec3 rounded() const {
        return {static_cast<double>(static_cast<float>(x)),
                static_cast<double>(static_cast<float>(y)),
                static_cast<double>(static_cast<float>(z))};
    }
    Vec3 component_min(const Vec3& o) const {
        return {std::min(x, o.x), std::min(y, o.y), std::min(z, o.z)};
    }
    Vec3 component_max(const Vec3& o) const {
        return {std::max(x, o.x), std::max(y, o.y), std::max(z, o.z)};
    }
};
inline Vec3 operator*(double s, const Vec3& v) { return v * s; }
inline double dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

struct Vec2f {
    float x = 0.0f, y = 0.0f;
    constexpr Vec2f() = default;
    constexpr Vec2f(float x_, float y_) : x(x_), y(y_) {}
    Vec2f operator+(const Vec2f& o) const { return {x + o.x, y + o.y}; }
    Vec2f operator-(const Vec2f& o) const { return {x - o.x, y - o.y}; }
    Vec2f operator*(float s) const { return {x * s, y * s}; }
};

struct IVec3 {
    int32_t x = 0, y = 0, z = 0;
    constexpr IVec3() = default;
    constexpr IVec3(int32_t x_, int32_t y_, int32_t z_) : x(x_), y(y_), z(z_) {}
    IVec3 operator+(const IVec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    IVec3 operator-(const IVec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    bool operator==(const IVec3& o) const { return x == o.x && y == o.y && z == o.z; }
    bool operator<(const IVec3& o) const { // lexicographic, for ordered storage keys
        if (x != o.x) return x < o.x;
        if (y != o.y) return y < o.y;
        return z < o.z;
    }
};

} // namespace obsidian

namespace std {
template <>
struct hash<obsidian::IVec3> {
    size_t operator()(const obsidian::IVec3& v) const noexcept {
        size_t h = std::hash<int32_t>{}(v.x);
        h ^= std::hash<int32_t>{}(v.y + 0x9e3779b9 + (h << 6) + (h >> 2));
        h ^= std::hash<int32_t>{}(v.z + 0x9e3779b9 + (h << 6) + (h >> 2));
        return h;
    }
};
} // namespace std

namespace obsidian {

// Floor division / positive modulo for world coordinates (block -> sub-chunk).
constexpr int32_t floor_div(int32_t a, int32_t b) {
    int32_t q = a / b;
    int32_t r = a % b;
    if (r != 0 && ((r < 0) != (b < 0))) --q;
    return q;
}
constexpr int32_t positive_mod(int32_t a, int32_t b) {
    int32_t r = a % b;
    return r < 0 ? r + (b < 0 ? -b : b) : r;
}

// Axis-aligned box. Intersections use strict inequalities (touching faces are
// contact, not overlap), matching the reference Aabb::intersects.
struct Aabb {
    Vec3 min{}, max{};
    constexpr Aabb() = default;
    constexpr Aabb(Vec3 mn, Vec3 mx) : min(mn), max(mx) {}
    static Aabb from_block(IVec3 p) {
        return {{static_cast<double>(p.x), static_cast<double>(p.y), static_cast<double>(p.z)},
                {static_cast<double>(p.x) + 1.0, static_cast<double>(p.y) + 1.0,
                 static_cast<double>(p.z) + 1.0}};
    }
    Aabb translated(const Vec3& d) const { return {min + d, max + d}; }
    Aabb swept(const Vec3& d) const {
        Aabb e = translated(d);
        return {min.component_min(e.min), max.component_max(e.max)};
    }
    Aabb grown(double amount) const {
        Vec3 a{amount, amount, amount};
        return {min - a, max + a};
    }
    bool intersects(const Aabb& o) const {
        return max.x > o.min.x && min.x < o.max.x && max.y > o.min.y && min.y < o.max.y &&
               max.z > o.min.z && min.z < o.max.z;
    }
    bool contains_point(const Vec3& p) const {
        return p.x >= min.x && p.x < max.x && p.y >= min.y && p.y < max.y && p.z >= min.z &&
               p.z < max.z;
    }
    Vec3 center() const { return (min + max) * 0.5; }
    bool is_zero_volume() const { return max.x <= min.x || max.y <= min.y || max.z <= min.z; }
};

// Column-major 4x4 matrix (Vulkan/GL convention), float precision.
struct Mat4 {
    std::array<float, 16> m{};
    static Mat4 identity() {
        Mat4 r{};
        r.m = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        return r;
    }
    static Mat4 perspective_radians(float fov_y_rad, float aspect, float near_plane,
                                    float far_plane) {
        Mat4 r{};
        float f = 1.0f / std::tan(fov_y_rad * 0.5f);
        r.m[0] = f / aspect;
        r.m[5] = f;
        r.m[10] = far_plane / (near_plane - far_plane);
        r.m[11] = -1.0f;
        r.m[14] = (far_plane * near_plane) / (near_plane - far_plane);
        return r;
    }
    static Mat4 look_at(const Vec3& eye, const Vec3& target, const Vec3& up_hint) {
        Vec3 fwd = (target - eye) / (target - eye).length();
        Vec3 side = cross(fwd, up_hint);
        if (side.length_squared() < 1e-12f) side = {1, 0, 0};
        side = side / side.length();
        Vec3 up = cross(side, fwd);
        Mat4 r = identity();
        r.m[0] = static_cast<float>(side.x);
        r.m[1] = static_cast<float>(up.x);
        r.m[2] = static_cast<float>(-fwd.x);
        r.m[4] = static_cast<float>(side.y);
        r.m[5] = static_cast<float>(up.y);
        r.m[6] = static_cast<float>(-fwd.y);
        r.m[8] = static_cast<float>(side.z);
        r.m[9] = static_cast<float>(up.z);
        r.m[10] = static_cast<float>(-fwd.z);
        r.m[12] = static_cast<float>(-dot(side, eye));
        r.m[13] = static_cast<float>(-dot(up, eye));
        r.m[14] = static_cast<float>(dot(fwd, eye));
        return r;
    }
    Mat4 operator*(const Mat4& o) const {
        Mat4 r{};
        for (int col = 0; col < 4; ++col)
            for (int row = 0; row < 4; ++row) {
                float s = 0.0f;
                for (int k = 0; k < 4; ++k) s += m[k * 4 + row] * o.m[col * 4 + k];
                r.m[col * 4 + row] = s;
            }
        return r;
    }
};

// --- Bedrock look math -------------------------------------------------------
// Minecraft's sine table: 65536 f32 entries sampled at i / 10430.378.
inline double minecraft_sin(double value) {
    static const std::array<float, 65536> table = [] {
        std::array<float, 65536> t{};
        for (int i = 0; i < 65536; ++i)
            t[static_cast<size_t>(i)] =
                std::sin(static_cast<float>(i) / 10430.378f);
        return t;
    }();
    auto idx = static_cast<int32_t>(static_cast<float>(value) * 10430.378f);
    return static_cast<double>(table[static_cast<uint16_t>(idx)]);
}
inline double minecraft_cos(double value) {
    static const std::array<float, 65536> table = [] {
        std::array<float, 65536> t{};
        for (int i = 0; i < 65536; ++i)
            t[static_cast<size_t>(i)] =
                std::sin(static_cast<float>(i) / 10430.378f);
        return t;
    }();
    auto idx = static_cast<int32_t>(static_cast<float>(value) * 10430.378f + 16384.0f);
    return static_cast<double>(table[static_cast<uint16_t>(idx)]);
}
inline float wrap_degrees(float degrees) {
    float r = std::fmod(degrees + 180.0f, 360.0f);
    if (r < 0.0f) r += 360.0f;
    return r - 180.0f;
}
// Vanilla look vector for degree yaw/pitch (pitch positive looking down).
inline Vec3 view_direction(float pitch_degrees, float yaw_degrees) {
    double pitch = -static_cast<double>(pitch_degrees) * 3.14159265358979323846 / 180.0;
    double yaw = -static_cast<double>(yaw_degrees) * 3.14159265358979323846 / 180.0 -
                 3.14159265358979323846;
    double horizontal = -minecraft_cos(pitch);
    return {minecraft_sin(yaw) * horizontal, minecraft_sin(pitch),
            minecraft_cos(yaw) * horizontal};
}

} // namespace obsidian
