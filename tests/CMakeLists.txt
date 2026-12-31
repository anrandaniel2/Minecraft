add_executable(obsidian_tests
    test_main.cpp
    test_core.cpp
    test_protocol.cpp
    test_world.cpp
)
target_link_libraries(obsidian_tests PRIVATE obsidian_core obsidian_protocol obsidian_world)
target_compile_options(obsidian_tests PRIVATE -Wall -Wextra)
add_test(NAME obsidian_tests COMMAND obsidian_tests)
