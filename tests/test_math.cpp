#include "engine/core/test/test.h"
#include "engine/core/math/vec.h"
#include "engine/core/math/mat.h"
#include "engine/core/math/quat.h"
#include "engine/core/math/aabb.h"
#include "engine/core/math/math_utils.h"

using namespace obsidian::math;

OBS_TEST(vec3_basic_ops) {
    vec3 a(1, 2, 3), b(4, 5, 6);
    OBS_CHECK_EQ(a + b, vec3(5, 7, 9));
    OBS_CHECK_EQ(b - a, vec3(3, 3, 3));
    OBS_CHECK_EQ(a * 2.0f, vec3(2, 4, 6));
    OBS_CHECK_FLOAT_EQ(a.dot(b), 32.0f, 1e-5f);          // 4+10+18
    OBS_CHECK_EQ(a.cross(b), vec3(-3, 6, -3));
    OBS_CHECK_FLOAT_EQ(a.length(), std::sqrt(14.0f), 1e-5f);
    vec3 n = a.normalized();
    OBS_CHECK_FLOAT_EQ(n.length(), 1.0f, 1e-5f);
}

OBS_TEST(vec3_floor_block_coords) {
    // Negative coordinates must round toward -inf for chunk math.
    vec3 p(-1.2f, 5.9f, -3.7f);
    vec3 f = p.floor();
    OBS_CHECK_EQ(f, vec3(-2, 5, -4));
}

OBS_TEST(mat4_multiply_identity) {
    Mat4 m = Mat4::translation({1, 2, 3});
    Mat4 i = Mat4::identity();
    Mat4 r = m * i;
    vec4 v(0, 0, 0, 1);
    vec4 rv = r * v;
    OBS_CHECK_EQ(rv, vec4(1, 2, 3, 1));
}

OBS_TEST(mat4_perspective_sane) {
    Mat4 p = Mat4::perspective(PI / 3.0f, 16.0f / 9.0f, 0.1f, 1000.0f);
    // A point on the near plane in front of the camera maps to w>0, z in [-1,1].
    vec4 near_point(0, 0, -0.1f, 1);
    vec4 c = p * near_point;
    OBS_CHECK(c.w > 0);
}

OBS_TEST(mat4_look_at_forward_is_neg_z) {
    Mat4 v = Mat4::look_at({0,0,0}, {0,0,-1}, {0,1,0});
    // Transform the view direction; in view space camera looks down -Z.
    vec4 c = v * vec4(0, 0, -1, 1);
    OBS_CHECK_FLOAT_EQ(c.z, -1.0f, 1e-4f);
}

OBS_TEST(quat_rotation_around_y) {
    Quat q = Quat::from_axis_angle({0, 1, 0}, PI / 2.0f); // +90deg about Y
    vec3 v = q.rotate({1, 0, 0});                         // +X -> -Z
    OBS_CHECK_FLOAT_EQ(v.x, 0.0f, 1e-4f);
    OBS_CHECK_FLOAT_EQ(v.z, -1.0f, 1e-4f);
    OBS_CHECK_FLOAT_EQ(v.y, 0.0f, 1e-4f);
}

OBS_TEST(aabb_intersection_and_containment) {
    AABB a({0,0,0}, {1,1,1});
    AABB b({0.5f, 0.5f, 0.5f}, {2,2,2});
    OBS_CHECK(a.intersects(b));
    OBS_CHECK(b.intersects(a));
    OBS_CHECK(a.contains({0.2f, 0.3f, 0.4f}));
    OBS_CHECK(!a.contains({1.5f, 0.1f, 0.1f}));
    AABB c({2,2,2}, {3,3,3});
    OBS_CHECK(!a.intersects(c));
}

OBS_TEST(math_utils_floor_div) {
    OBS_CHECK_EQ(floor_div(-1, 16), -1);
    OBS_CHECK_EQ(floor_div(-17, 16), -2);
    OBS_CHECK_EQ(floor_div(31, 16), 1);
    OBS_CHECK_EQ(floor_mod(-1, 16), 15);
    OBS_CHECK_EQ(floor_mod(-17, 16), 15);
    OBS_CHECK_FLOAT_EQ(wrap_angle(3.0f * PI), PI, 1e-3f);
}
