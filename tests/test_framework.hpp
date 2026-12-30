#pragma once
#include <cmath>
#include <cstdio>

namespace testfw {
inline int& checks() { static int n = 0; return n; }
inline int& failures() { static int n = 0; return n; }
inline void report(bool ok, const char* expr, const char* file, int line) {
    ++checks();
    if (!ok) {
        ++failures();
        std::printf("FAIL %s:%d  CHECK(%s)\n", file, line, expr);
    }
}
inline bool near(double a, double b, double eps) { return std::abs(a - b) <= eps; }
} // namespace testfw

#define CHECK(cond) ::testfw::report(static_cast<bool>(cond), #cond, __FILE__, __LINE__)
#define CHECK_NEAR(a, b, eps) \
    ::testfw::report(::testfw::near((a), (b), (eps)), #a " ~ " #b, __FILE__, __LINE__)
