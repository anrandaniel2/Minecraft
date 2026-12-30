// =============================================================================
// OBSIDIAN - Minimal, dependency-free unit-test framework
// -----------------------------------------------------------------------------
// Registered tests run through obs_run_all_tests(). Designed to be header-only
// so it can sit at the bottom of a single test translation unit or be included
// widely. Each test is a free function; the runner collects pass/fail and
// prints a deterministic report.
// =============================================================================
#pragma once

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <sstream>
#include <functional>

namespace obsidian::test {

struct TestEntry {
    std::string name;
    std::function<void()> fn;
};

struct TestRegistry;                 // forward
inline TestRegistry& registry();     // declared before use by AutoRegister

struct TestRegistry {
    std::vector<TestEntry> entries;
    std::string current_name;
    std::string failure;

    struct AutoRegister {
        AutoRegister(const char* name, std::function<void()> fn) {
            registry().entries.push_back({name, std::move(fn)});
        }
    };

    int run_all() {
        int passed = 0;
        int failed = 0;
        std::string first_failure;
        for (auto& e : entries) {
            current_name = e.name;
            failure.clear();
            try {
                e.fn();
            } catch (const std::exception& ex) {
                failure = std::string("exception: ") + ex.what();
            }
            if (failure.empty()) {
                ++passed;
                std::printf("  [ PASS ] %s\n", e.name.c_str());
            } else {
                ++failed;
                if (first_failure.empty()) {
                    first_failure = e.name + " -> " + failure;
                }
                std::printf("  [ FAIL ] %s\n          %s\n", e.name.c_str(), failure.c_str());
            }
        }
        std::printf("\n%d tests, %d passed, %d failed\n",
                    (int)entries.size(), passed, failed);
        if (!first_failure.empty()) {
            std::printf("\nFirst failure: %s\n", first_failure.c_str());
        }
        return failed == 0 ? 0 : 1;
    }
};

inline TestRegistry& registry() {
    static TestRegistry inst;
    return inst;
}


// Internal assertion helpers ---------------------------------------------------
inline void report_failure(const char* expr, const std::string& detail) {
    auto& r = registry();
    std::ostringstream os;
    os << expr;
    if (!detail.empty()) os << " [" << detail << "]";
    if (!r.failure.empty()) r.failure += "; ";
    r.failure += os.str();
}

} // namespace obsidian::test

// Registration macro -----------------------------------------------------------
#define OBS_TEST(name)                                                          \
    static void name();                                                         \
    static ::obsidian::test::TestRegistry::AutoRegister                         \
        _obs_reg_##name(#name, name);                                           \
    static void name()

#define OBS_CHECK(cond)                                                        \
    do {                                                                       \
        if (!(cond)) {                                                         \
            ::obsidian::test::report_failure("OBS_CHECK(" #cond ")", "");      \
            return;                                                            \
        }                                                                      \
    } while (0)

#define OBS_CHECK_EQ(a, b)                                                     \
    do {                                                                       \
        auto _va = (a); auto _vb = (b);                                        \
        if (!(_va == _vb)) {                                                   \
            std::ostringstream _os; _os << _va << " != " << _vb;               \
            ::obsidian::test::report_failure("OBS_CHECK_EQ(" #a "," #b ")",    \
                                             _os.str());                       \
            return;                                                            \
        }                                                                      \
    } while (0)

#define OBS_CHECK_NE(a, b)                                                     \
    do {                                                                       \
        auto _va = (a); auto _vb = (b);                                        \
        if (!(_va != _vb)) {                                                   \
            std::ostringstream _os; _os << _va << " == " << _vb;               \
            ::obsidian::test::report_failure("OBS_CHECK_NE(" #a "," #b ")",    \
                                             _os.str());                       \
            return;                                                            \
        }                                                                      \
    } while (0)

#define OBS_CHECK_LT(a, b)                                                     \
    do {                                                                       \
        auto _va = (a); auto _vb = (b);                                        \
        if (!(_va < _vb)) {                                                    \
            std::ostringstream _os; _os << _va << " !< " << _vb;               \
            ::obsidian::test::report_failure("OBS_CHECK_LT(" #a "," #b ")",    \
                                             _os.str());                       \
            return;                                                            \
        }                                                                      \
    } while (0)

#define OBS_CHECK_LE(a, b)                                                     \
    do {                                                                       \
        auto _va = (a); auto _vb = (b);                                        \
        if (!(_va <= _vb)) {                                                   \
            std::ostringstream _os; _os << _va << " !<= " << _vb;              \
            ::obsidian::test::report_failure("OBS_CHECK_LE(" #a "," #b ")",    \
                                             _os.str());                       \
            return;                                                            \
        }                                                                      \
    } while (0)

#define OBS_CHECK_GT(a, b)                                                     \
    do {                                                                       \
        auto _va = (a); auto _vb = (b);                                        \
        if (!(_va > _vb)) {                                                    \
            std::ostringstream _os; _os << _va << " !> " << _vb;               \
            ::obsidian::test::report_failure("OBS_CHECK_GT(" #a "," #b ")",    \
                                             _os.str());                       \
            return;                                                            \
        }                                                                      \
    } while (0)

// Hard precondition: abort the test when unmet (distinct failure label).
#define OBS_REQUIRE(cond)                                                      \
    do {                                                                       \
        if (!(cond)) {                                                         \
            ::obsidian::test::report_failure("OBS_REQUIRE(" #cond ")", "");    \
            return;                                                            \
        }                                                                      \
    } while (0)

#define OBS_CHECK_FLOAT_EQ(a, b, eps)                                          \
    do {                                                                       \
        auto _va = (a); auto _vb = (b);                                        \
        if (::obsidian::test::detail::absd(_va - _vb) > (eps)) {               \
            std::ostringstream _os; _os << _va << " !=~ " << _vb;              \
            ::obsidian::test::report_failure("OBS_CHECK_FLOAT_EQ(" #a "," #b ")", \
                                             _os.str());                       \
            return;                                                            \
        }                                                                      \
    } while (0)

#define OBS_FAIL(msg)                                                          \
    do {                                                                       \
        ::obsidian::test::report_failure("OBS_FAIL", (msg));                   \
        return;                                                                \
    } while (0)

namespace obsidian::test::detail {
    template <typename T> double absd(T v) { return v < 0 ? -double(v) : double(v); }
    inline double absd(double v) { return v < 0 ? -v : v; }
    inline double absd(float v) { return v < 0 ? -v : v; }
}

inline int obs_run_all_tests() {
    return ::obsidian::test::registry().run_all();
}
