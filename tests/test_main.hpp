// Minimal self-contained test harness (no external test framework download required).
#pragma once

#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace obsidian::test {

struct Case {
    const char* name;
    std::function<void()> fn;
};

std::vector<Case>& registry();

struct Registrar {
    Registrar(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

struct Failure {
    std::string message;
};

}  // namespace obsidian::test

#define OBS_TEST(name)                                                                  \
    static void name();                                                                 \
    static const ::obsidian::test::Registrar name##_registrar(#name, &name);            \
    static void name()

#define OBS_CHECK(cond)                                                                 \
    do {                                                                                \
        if (!(cond)) {                                                                  \
            throw ::obsidian::test::Failure{std::string(__FILE__) + ":" +               \
                                            std::to_string(__LINE__) + ": " #cond};     \
        }                                                                               \
    } while (0)
