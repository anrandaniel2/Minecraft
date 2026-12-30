// =============================================================================
// OBSIDIAN - 4x4 matrix math (column-major, OpenGL convention)
// =============================================================================
#pragma once

#include "engine/core/math/vec.h"
#include <cmath>
#include <ostream>

namespace obsidian::math {

// Column-major 4x4 matrix. m[col*4 + row].
struct Mat4 {
    float m[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};

    static Mat4 identity() { return Mat4{}; }

    constexpr float& operator()(int row, int col) { return m[col * 4 + row]; }
    constexpr float operator()(int row, int col) const { return m[col * 4 + row]; }

    Mat4 operator*(const Mat4& o) const {
        Mat4 r;
        for (int c = 0; c < 4; ++c) {
            for (int rrow = 0; rrow < 4; ++rrow) {
                float sum = 0;
                for (int k = 0; k < 4; ++k)
                    sum += (*this)(rrow, k) * o(k, c);
                r(rrow, c) = sum;
            }
        }
        return r;
    }

    vec4 operator*(const vec4& v) const {
        return {
            m[0]*v.x + m[4]*v.y + m[8]*v.z  + m[12]*v.w,
            m[1]*v.x + m[5]*v.y + m[9]*v.z  + m[13]*v.w,
            m[2]*v.x + m[6]*v.y + m[10]*v.z + m[14]*v.w,
            m[3]*v.x + m[7]*v.y + m[11]*v.z + m[15]*v.w,
        };
    }

    static Mat4 translation(const vec3& t) {
        Mat4 r;
        r(0,3) = t.x; r(1,3) = t.y; r(2,3) = t.z;
        return r;
    }

    static Mat4 scaling(const vec3& s) {
        Mat4 r;
        r(0,0) = s.x; r(1,1) = s.y; r(2,2) = s.z;
        return r;
    }

    static Mat4 perspective(float fovy_rad, float aspect, float near, float far) {
        Mat4 r{}; // zeroed except diagonal later
        for (float& v : r.m) v = 0;
        float f = 1.0f / std::tan(fovy_rad * 0.5f);
        r(0,0) = f / aspect;
        r(1,1) = f;
        r(2,2) = (far + near) / (near - far);
        r(3,2) = -1.0f;
        r(2,3) = (2.0f * far * near) / (near - far);
        return r;
    }

    static Mat4 ortho(float left, float right, float bottom, float top,
                      float near, float far) {
        Mat4 r{};
        for (float& v : r.m) v = 0;
        r(0,0) = 2.0f / (right - left);
        r(1,1) = 2.0f / (top - bottom);
        r(2,2) = -2.0f / (far - near);
        r(0,3) = -(right + left) / (right - left);
        r(1,3) = -(top + bottom) / (top - bottom);
        r(2,3) = -(far + near) / (far - near);
        r(3,3) = 1.0f;
        return r;
    }

    static Mat4 look_at(const vec3& eye, const vec3& center, const vec3& up) {
        vec3 f = (center - eye).normalized();
        vec3 s = f.cross(up).normalized();
        vec3 u = s.cross(f);
        Mat4 r;
        r(0,0) = s.x;  r(0,1) = s.y;  r(0,2) = s.z;  r(0,3) = 0;
        r(1,0) = u.x;  r(1,1) = u.y;  r(1,2) = u.z;  r(1,3) = 0;
        r(2,0) = -f.x; r(2,1) = -f.y; r(2,2) = -f.z; r(2,3) = 0;
        r(3,0) = 0;    r(3,1) = 0;    r(3,2) = 0;    r(3,3) = 1;
        return r * translation({-eye.x, -eye.y, -eye.z});
    }

    // Right-handed rotation about an arbitrary unit axis.
    static Mat4 rotation(float angle_rad, const vec3& axis) {
        vec3 a = axis.normalized();
        float c = std::cos(angle_rad), s = std::sin(angle_rad);
        float t = 1.0f - c;
        Mat4 r;
        r(0,0) = t*a.x*a.x + c;      r(0,1) = t*a.x*a.y - s*a.z; r(0,2) = t*a.x*a.z + s*a.y;
        r(1,0) = t*a.x*a.y + s*a.z;  r(1,1) = t*a.y*a.y + c;     r(1,2) = t*a.y*a.z - s*a.x;
        r(2,0) = t*a.x*a.z - s*a.y;  r(2,1) = t*a.y*a.z + s*a.x; r(2,2) = t*a.z*a.z + c;
        return r;
    }
};

inline std::ostream& operator<<(std::ostream& os, const Mat4& m) {
    os << "Mat4[";
    for (int i = 0; i < 16; ++i) os << (i ? "," : "") << m.m[i];
    return os << "]";
}

} // namespace obsidian::math
