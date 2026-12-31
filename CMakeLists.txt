# =============================================================================
# OBSIDIAN - Native C++ Minecraft Bedrock Client
# =============================================================================
# Custom engine + custom rendering infrastructure. No third-party game engine.
#
# Build layout:
#   - obsidian_core   : the engine + world + gameplay library (always built)
#   - obsidian_tests  : comprehensive unit-test runner (always built / runnable)
#   - obsidian_app    : the live client (headless-safe; requires display/Vulkan
#                       on real targets; OFF in CI/headless sandboxes)
#
# Headless / sandbox note:
#   Vulkan, SDL3 and GLFW are optional dependencies. On a machine without a
#   display or Vulkan SDK the renderer and app targets are skipped so that the
#   core library and the entire test suite still build and run. This keeps the
#   verifiable surface (engine, world, meshing, physics, protocol) always green.
# =============================================================================

cmake_minimum_required(VERSION 3.20)
project(Obsidian VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

include(GNUInstallDirs)
enable_testing()

# ---------------------------------------------------------------------------
# Options
# ---------------------------------------------------------------------------
option(OBS_BUILD_TESTS "Build the unit-test runner" ON)
option(OBS_BUILD_APP   "Build the live client application" OFF)
option(OBS_BUILD_RENDERER "Build the Vulkan renderer (needs Vulkan SDK)" OFF)
option(OBS_WERROR "Treat warnings as errors" OFF)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  add_compile_options(-Wall -Wextra)
  if(OBS_WERROR)
    add_compile_options(-Werror)
  endif()
endif()

# ---------------------------------------------------------------------------
# Core sources (engine + world + gameplay + protocol + meshing)
# ---------------------------------------------------------------------------
file(GLOB_RECURSE OBS_CORE_SOURCES
  CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/engine/*.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/world/*.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/gameplay/*.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/gameplay/mobile/*.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/networking/*.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/graphics/terrain/*.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/graphics/lighting/*.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/resources/*.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/audio/*.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/client/*.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/json/*.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/jsonui/*.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/runtime/*.cpp"
)

add_library(obsidian_core STATIC ${OBS_CORE_SOURCES})
target_include_directories(obsidian_core PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(obsidian_core PUBLIC cxx_std_20)
target_link_libraries(obsidian_core PUBLIC Threads::Threads)

find_package(Threads REQUIRED)

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(OBS_BUILD_TESTS)
  file(GLOB_RECURSE OBS_TEST_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")
  add_executable(obsidian_tests ${OBS_TEST_SOURCES})
  target_link_libraries(obsidian_tests PRIVATE obsidian_core)

  add_test(NAME obsidian_tests COMMAND obsidian_tests)
endif()

# ---------------------------------------------------------------------------
# Renderer + application (optional, display/Vulkan dependent)
# ---------------------------------------------------------------------------
if(OBS_BUILD_RENDERER)
  add_subdirectory(graphics/vulkan)
endif()

if(OBS_BUILD_APP)
  add_subdirectory(platform)
endif()

# ---------------------------------------------------------------------------
# Documentation / convenience
# ---------------------------------------------------------------------------
add_custom_target(docs COMMENT "Documentation lives under docs/")
