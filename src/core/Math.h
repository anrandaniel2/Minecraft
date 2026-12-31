#pragma once
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace obsidian {

constexpr float PI = 3.14159265358979323846f;
constexpr float DEG2RAD = PI / 180.0f;

struct Vec2 {
    float x = 0, y = 0;
    Vec2() = default;
    Vec2(float x_, float y_) : x(x_), y(y_) {}
};

struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3() = default;
    Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3 operator-() const { return {-x, -y, -z}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    float lengthSq() const { return x * x + y * y + z * z; }
    float length() const { return std::sqrt(lengthSq()); }
    Vec3 normalized() const { float l = length(); return l > 1e-6f ? (*this) * (1.0f / l) : Vec3{}; }
    float dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
    Vec3 cross(const Vec3& o) const {
        return {y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x};
    }
};

struct IVec3 {
    int32_t x = 0, y = 0, z = 0;
    IVec3() = default;
    IVec3(int32_t x_, int32_t y_, int32_t z_) : x(x_), y(y_), z(z_) {}
    bool operator==(const IVec3& o) const { return x == o.x && y == o.y && z == o.z; }
    IVec3 operator+(const IVec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    IVec3 operator-(const IVec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
};

struct IVec2 {
    int32_t x = 0, z = 0;
    bool operator==(const IVec2& o) const { return x == o.x && z == o.z; }
};

struct AABB {
    Vec3 min, max;
    AABB() = default;
    AABB(Vec3 lo, Vec3 hi) : min(lo), max(hi) {}
    bool intersects(const AABB& o) const {
        return min.x < o.max.x && max.x > o.min.x &&
               min.y < o.max.y && max.y > o.min.y &&
               min.z < o.max.z && max.z > o.min.z;
    }
    bool contains(Vec3 p) const {
        return p.x >= min.x && p.x <= max.x && p.y >= min.y && p.y <= max.y && p.z >= min.z && p.z <= max.z;
    }
};

struct Frustum {
    // 6 planes: ax+by+cz+d >= 0 is inside
    float p[6][4]{};
    void extract(const float m[16]) {
        // column-major projection*view matrix (Vulkan clip space z in [0,1])
        auto set = [&](int idx, float a, float b, float c, float d) {
            float inv = 1.0f / std::sqrt(a * a + b * b + c * c);
            p[idx][0] = a * inv; p[idx][1] = b * inv; p[idx][2] = c * inv; p[idx][3] = d * inv;
        };
        set(0, m[3] + m[0], m[7] + m[4], m[11] + m[8], m[15] + m[12]); // left
        set(1, m[3] - m[0], m[7] - m[4], m[11] - m[8], m[15] - m[12]); // right
        set(2, m[3] + m[1], m[7] + m[5], m[11] + m[9], m[15] + m[13]); // bottom
        set(3, m[3] - m[1], m[7] - m[5], m[11] - m[9], m[15] - m[13]); // top
        set(4, m[2], m[6], m[10], m[14]);                               // near
        set(5, m[3] - m[2], m[7] - m[6], m[11] - m[10], m[15] - m[14]); // far
    }
    bool intersectsAABB(const AABB& b) const {
        for (int i = 0; i < 6; ++i) {
            const float* pl = p[i];
            Vec3 v{pl[0] > 0 ? b.max.x : b.min.x,
                   pl[1] > 0 ? b.max.y : b.min.y,
                   pl[2] > 0 ? b.max.z : b.min.z};
            if (v.x * pl[0] + v.y * pl[1] + v.z * pl[2] + pl[3] < 0) return false;
        }
        return true;
    }
};

struct Mat4 {
    float m[16]{}; // column-major
    static Mat4 identity() { Mat4 r; r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1; return r; }
    static Mat4 perspective(float fovY, float aspect, float nearZ, float farZ) {
        Mat4 r;
        float f = 1.0f / std::tan(fovY * 0.5f);
        r.m[0] = f / aspect;
        r.m[5] = f;
        r.m[10] = farZ / (nearZ - farZ);
        r.m[11] = -1.0f;
        r.m[14] = nearZ * farZ / (nearZ - farZ);
        return r;
    }
    static Mat4 lookAt(const Vec3& eye, const Vec3& target, const Vec3& up) {
        Vec3 f = (target - eye).normalized();
        Vec3 s = f.cross(up).normalized();
        Vec3 u = s.cross(f);
        Mat4 r;
        r.m[0] = s.x; r.m[4] = s.y; r.m[8] = s.z;  r.m[12] = -s.dot(eye);
        r.m[1] = u.x; r.m[5] = u.y; r.m[9] = u.z;  r.m[13] = -u.dot(eye);
        r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z; r.m[14] = f.dot(eye);
        r.m[15] = 1;
        return r;
    }
    static Mat4 multiply(const Mat4& a, const Mat4& b) {
        Mat4 r;
        for (int c = 0; c < 4; ++c)
            for (int row = 0; row < 4; ++row) {
                float sum = 0;
                for (int k = 0; k < 4; ++k) sum += a.m[k * 4 + row] * b.m[c * 4 + k];
                r.m[c * 4 + row] = sum;
            }
        return r;
    }
};

inline float wrapAngle(float a) {
    while (a > PI) a -= 2 * PI;
    while (a < -PI) a += 2 * PI;
    return a;
}
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline int floorDiv(int a, int b) { return (a >= 0 ? a : a - b + 1) / b; }

} // namespace obsidian
