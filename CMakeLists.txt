cmake_minimum_required(VERSION 3.20)

project(Obsidian
    VERSION 0.1.0
    DESCRIPTION "Obsidian: native C++20 Minecraft Bedrock Edition client"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(OBSIDIAN_BUILD_TESTS "Build the unit tests" ON)

# Core, protocol and world-format libraries. No third-party game engine is used.
add_subdirectory(src/core)
add_subdirectory(src/protocol)
add_subdirectory(src/world)

if(OBSIDIAN_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
