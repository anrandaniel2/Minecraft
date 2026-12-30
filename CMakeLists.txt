cmake_minimum_required(VERSION 3.20)
project(Obsidian VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(OBSIDIAN_VULKAN "Build the Vulkan renderer (requires the Vulkan SDK/loader)" ON)
option(OBSIDIAN_SDL "Build the SDL3 window backend (requires SDL3)" OFF)
option(OBSIDIAN_OPENAL "Build the OpenAL audio backend (requires OpenAL)" OFF)
option(OBSIDIAN_ZLIB "Enable zlib inflate for .mcpack entries" ON)
option(OBSIDIAN_TESTS "Build the test suite" ON)
option(OBSIDIAN_SANITIZERS "Build with ASan+UBSan" OFF)

if(OBSIDIAN_SANITIZERS)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all)
  add_link_options(-fsanitize=address,undefined)
endif()

# --- optional dependencies (probed; missing = honest fallback, not errors)
set(OBSIDIAN_HAS_VULKAN OFF)
if(OBSIDIAN_VULKAN)
  find_package(Vulkan QUIET)
  if(Vulkan_FOUND)
    set(OBSIDIAN_HAS_VULKAN ON)
    message(STATUS "Obsidian: Vulkan SDK found -> Vulkan renderer compiled in")
  else()
    message(STATUS "Obsidian: Vulkan SDK not found -> headless fallback (install the Vulkan SDK to enable rendering)")
  endif()
endif()

set(OBSIDIAN_HAS_SDL3 OFF)
if(OBSIDIAN_SDL)
  find_package(SDL3 QUIET)
  if(SDL3_FOUND)
    set(OBSIDIAN_HAS_SDL3 ON)
    message(STATUS "Obsidian: SDL3 found -> window backend compiled in")
  else()
    message(STATUS "Obsidian: SDL3 not found -> headless platform only")
  endif()
endif()

set(OBSIDIAN_HAS_OPENAL OFF)
if(OBSIDIAN_OPENAL)
  find_package(OpenAL QUIET)
  if(OpenAL_FOUND)
    set(OBSIDIAN_HAS_OPENAL ON)
  else()
    message(STATUS "Obsidian: OpenAL not found -> null audio engine")
  endif()
endif()

set(OBSIDIAN_HAS_ZLIB OFF)
if(OBSIDIAN_ZLIB)
  find_package(ZLIB QUIET)
  if(ZLIB_FOUND)
    set(OBSIDIAN_HAS_ZLIB ON)
  else()
    message(STATUS "Obsidian: zlib not found -> stored-only .mcpack reading")
  endif()
endif()

# --- library -------------------------------------------------------------
file(GLOB_RECURSE OBSIDIAN_SOURCES CONFIGURE_DEPENDS
  src/engine/core/*.cpp
  src/platform/platform.cpp
  src/graphics/vulkan/vulkan_context.cpp
  src/world/*.cpp
  src/worldgen/*.cpp
  src/meshing/*.cpp
  src/gameplay/*.cpp
  src/networking/*.cpp
  src/ui/*.cpp
  src/assets/*.cpp
  src/app/application.cpp
  src/app/renderer.cpp
)
if(OBSIDIAN_HAS_SDL3)
  list(APPEND OBSIDIAN_SOURCES src/platform/platform_sdl.cpp)
endif()

add_library(obsidian_core STATIC ${OBSIDIAN_SOURCES})
target_include_directories(obsidian_core PUBLIC src)
target_compile_options(obsidian_core PRIVATE
  $<$<OR:$<CXX_COMPILER_ID:GNU>,$<CXX_COMPILER_ID:Clang>>:-Wall;-Wextra;-Wno-unused-parameter>)

if(OBSIDIAN_HAS_VULKAN)
  target_compile_definitions(obsidian_core PUBLIC OBSIDIAN_HAS_VULKAN=1)
  target_link_libraries(obsidian_core PUBLIC Vulkan::Vulkan)
endif()
if(OBSIDIAN_HAS_SDL3)
  target_compile_definitions(obsidian_core PUBLIC OBSIDIAN_HAS_SDL3=1)
  target_link_libraries(obsidian_core PUBLIC SDL3::SDL3)
endif()
if(OBSIDIAN_HAS_OPENAL)
  target_compile_definitions(obsidian_core PUBLIC OBSIDIAN_HAS_OPENAL=1)
  target_link_libraries(obsidian_core PUBLIC OpenAL::OpenAL)
endif()
if(OBSIDIAN_HAS_ZLIB)
  target_compile_definitions(obsidian_core PUBLIC OBSIDIAN_HAS_ZLIB=1)
  target_link_libraries(obsidian_core PUBLIC ZLIB::ZLIB)
endif()
find_package(Threads REQUIRED)
target_link_libraries(obsidian_core PUBLIC Threads::Threads)

add_executable(obsidian src/app/main.cpp)
target_link_libraries(obsidian PRIVATE obsidian_core)

if(OBSIDIAN_TESTS)
  enable_testing()
  file(GLOB OBSIDIAN_TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
  add_executable(obsidian_tests ${OBSIDIAN_TEST_SOURCES})
  target_link_libraries(obsidian_tests PRIVATE obsidian_core)
  add_test(NAME obsidian_tests COMMAND obsidian_tests)
endif()

# Shader compilation (optional, needs glslangValidator at build time).
find_program(GLSLANG_VALIDATOR glslangValidator)
if(GLSLANG_VALIDATOR AND OBSIDIAN_HAS_VULKAN)
  set(SHADER_OUT_DIR ${CMAKE_CURRENT_BINARY_DIR}/shaders)
  file(MAKE_DIRECTORY ${SHADER_OUT_DIR})
  foreach(SHADER terrain sky)
    foreach(STAGE vert frag)
      add_custom_command(
        OUTPUT ${SHADER_OUT_DIR}/${SHADER}.${STAGE}.spv
        COMMAND ${GLSLANG_VALIDATOR} -V ${CMAKE_CURRENT_SOURCE_DIR}/src/graphics/shaders/${SHADER}.${STAGE}
                -o ${SHADER_OUT_DIR}/${SHADER}.${STAGE}.spv
        DEPENDS src/graphics/shaders/${SHADER}.${STAGE}
        COMMENT "Compiling ${SHADER}.${STAGE}")
      list(APPEND OBSIDIAN_SHADER_OUTPUTS ${SHADER_OUT_DIR}/${SHADER}.${STAGE}.spv)
    endforeach()
  endforeach()
  add_custom_target(obsidian_shaders DEPENDS ${OBSIDIAN_SHADER_OUTPUTS})
  add_dependencies(obsidian obsidian_shaders)
endif()
