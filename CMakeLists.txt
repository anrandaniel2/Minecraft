cmake_minimum_required(VERSION 3.20)
project(obsidian VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

file(GLOB_RECURSE OBSIDIAN_SOURCES CONFIGURE_DEPENDS
    engine/*.cpp renderer/*.cpp world/*.cpp chunks/*.cpp generation/*.cpp
    meshing/*.cpp gameplay/*.cpp physics/*.cpp entities/*.cpp inventory/*.cpp
    network/*.cpp protocol/*.cpp resources/*.cpp audio/*.cpp ui/*.cpp)
list(FILTER OBSIDIAN_SOURCES EXCLUDE REGEX "/platform/android/")
add_library(obsidian_core STATIC ${OBSIDIAN_SOURCES})
target_include_directories(obsidian_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(obsidian_core PUBLIC cxx_std_20)
find_package(Threads REQUIRED)
target_link_libraries(obsidian_core PUBLIC Threads::Threads)
add_executable(obsidian platform/main.cpp)
target_link_libraries(obsidian PRIVATE obsidian_core)

file(GLOB OBSIDIAN_TEST_SOURCES CONFIGURE_DEPENDS tests/*_test.cpp)
add_executable(obsidian_tests ${OBSIDIAN_TEST_SOURCES})
target_link_libraries(obsidian_tests PRIVATE obsidian_core)
enable_testing()
add_test(NAME obsidian_tests COMMAND obsidian_tests)
