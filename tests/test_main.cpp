#include "test_framework.hpp"

#include <cstdio>

void run_world_tests();
void run_meshing_tests();
void run_gameplay_tests();
void run_systems_tests();

int main() {
    run_world_tests();
    run_meshing_tests();
    run_gameplay_tests();
    run_systems_tests();
    std::printf("checks=%d failures=%d\n", testfw::checks(), testfw::failures());
    if (testfw::failures() == 0) std::printf("ALL TESTS PASSED\n");
    return testfw::failures() == 0 ? 0 : 1;
}
