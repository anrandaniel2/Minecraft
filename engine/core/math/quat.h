// =============================================================================
// OBSIDIAN - Quaternion (used for camera/orientation + skeletal animation)
// =============================================================================
#pragma once

#include "engine/core/math/vec.h"
#include <cmath>
#include <ostream>

namespace obsidian::math {

struct Quat {
    float x = 0, y = 0, z = 0, w = 1;

    Quat() = default;
    constexpr Quat(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}

    static Quat identity() { return {0, 0, 0, 1}; }

    static Quat from_axis_angle(const vec3& axis, float angle_rad) {
        float h = angle_rad * 0.5f;
        float s = std::sin(h);
        vec3 a = axis.normalized();
        return {a.x * s, a.y * s, a.z * s, std::cos(h)};
    }

    Quat operator*(const Quat& o) const {
        return {
            w*o.x + x*o.w + y*o.z - z*o.y,
            w*o.y - x*o.z + y*o.w + z*o.x,
            w*o.z + x*o.y - y*o.x + z*o.w,
            w*o.w - x*o.x - y*o.y - z*o.z,
        };
    }

    Quat normalized() const {
        float l = std::sqrt(x*x + y*y + z*z + w*w);
        if (l < 1e-8f) return identity();
        return {x/l, y/l, z/l, w/l};
    }

    vec3 rotate(const vec3& v) const {
        // v' = q * v * q^-1  (v treated as quat with w=0)
        Quat q = normalized();
        Quat vq{v.x, v.y, v.z, 0};
        Quat r = q * vq * Quat{-q.x, -q.y, -q.z, q.w};
        return {r.x, r.y, r.z};
    }

    Quat conjugate() const { return {-x, -y, -z, w}; }
};

inline std::ostream& operator<<(std::ostream& os, const Quat& q) {
    return os << "Quat(" << q.x << "," << q.y << "," << q.z << "," << q.w << ")";
}

} // namespace obsidian::math
