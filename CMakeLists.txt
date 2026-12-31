cmake_minimum_required(VERSION 3.20)
project(Obsidian VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(OBSIDIAN_ANDROID "Build Android native library" OFF)
option(OBSIDIAN_BUILD_TESTS "Build host unit tests" ON)
option(OBSIDIAN_BUILD_BENCH "Build host benchmarks" ON)

if(ANDROID OR OBSIDIAN_ANDROID)
  set(OBSIDIAN_ANDROID ON)
  set(OBSIDIAN_BUILD_TESTS OFF)
  set(OBSIDIAN_BUILD_BENCH OFF)
else()
  add_compile_definitions(OBSIDIAN_DESKTOP=1)
endif()

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG")
set(CMAKE_C_FLAGS_RELEASE "-O3 -DNDEBUG")

# ---------------------------------------------------------------- third_party
set(TP "${CMAKE_CURRENT_SOURCE_DIR}/third_party")

# mbedTLS (crypto)
add_compile_definitions(MBEDTLS_ALLOW_PRIVATE_ACCESS=1
  MBEDTLS_CONFIG_FILE="${CMAKE_CURRENT_SOURCE_DIR}/src/core/mbedtls_config.h")
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MBEDTLS_LIBRARY ON CACHE BOOL "" FORCE)
set(MBEDTLS_CONFIG_FILE "${CMAKE_CURRENT_SOURCE_DIR}/src/core/mbedtls_config.h" CACHE STRING "" FORCE)
file(GLOB MBEDTLS_SRC "${TP}/mbedtls/library/*.c")
add_library(mbedtls STATIC ${MBEDTLS_SRC})
target_include_directories(mbedtls PUBLIC "${TP}/mbedtls/include" PRIVATE "${TP}/mbedtls/library")
target_compile_definitions(mbedtls PUBLIC MBEDTLS_CONFIG_FILE="${CMAKE_CURRENT_SOURCE_DIR}/src/core/mbedtls_config.h")
target_compile_options(mbedtls PRIVATE -w)

# miniz (zlib-compatible deflate/inflate)
add_library(miniz STATIC "${TP}/miniz/miniz.c" "${TP}/miniz/miniz_tdef.c" "${TP}/miniz/miniz_tinfl.c" "${TP}/miniz/miniz_zip.c")
target_include_directories(miniz PUBLIC "${TP}/miniz")
target_compile_definitions(miniz PUBLIC MINIZ_NO_TIME MINIZ_NO_ZLIB_COMPATIBLE_NAMES)
target_compile_options(miniz PRIVATE -w)

# ------------------------------------------------------------------ libraries
add_library(obsidian_core STATIC
  src/core/Crypto.cpp
  src/core/Zip.cpp
  src/core/ThreadPool.cpp
  src/core/Log.cpp
  src/core/Profiler.cpp
  src/core/Nbt.cpp
)
target_include_directories(obsidian_core PUBLIC src "${TP}" "${TP}/include" "${TP}/vulkan/include")
target_link_libraries(obsidian_core PUBLIC mbedtls miniz)
find_package(Threads REQUIRED)
target_link_libraries(obsidian_core PUBLIC Threads::Threads)

add_library(obsidian_net STATIC
  src/net/RakNet.cpp
  src/net/BatchCodec.cpp
  src/net/Packets.cpp
  src/net/Session.cpp
  src/net/Discovery.cpp
  src/net/Jwt.cpp
)
target_link_libraries(obsidian_net PUBLIC obsidian_core)

add_library(obsidian_world STATIC
  src/world/Chunk.cpp
  src/world/BlockRegistry.cpp
  src/world/Lighting.cpp
  src/world/World.cpp
  src/world/ChunkPipeline.cpp
)
target_link_libraries(obsidian_world PUBLIC obsidian_core)

add_library(obsidian_game STATIC
  src/game/Physics.cpp
  src/game/Interaction.cpp
  src/game/GameClient.cpp
)
target_link_libraries(obsidian_game PUBLIC obsidian_net obsidian_world)

add_library(obsidian_ui STATIC
  src/ui/Resources.cpp
  src/ui/Font.cpp
  src/ui/Ui.cpp
  src/ui/Screens.cpp
)
target_link_libraries(obsidian_ui PUBLIC obsidian_core)

add_library(obsidian_render STATIC
  src/render/VulkanDevice.cpp
  src/render/Shaders.cpp
  src/render/ChunkMesher.cpp
  src/render/Atlas.cpp
  src/render/Renderer.cpp
)
target_link_libraries(obsidian_render PUBLIC obsidian_core obsidian_world obsidian_ui)

if(OBSIDIAN_ANDROID)
  add_library(obsidian SHARED src/android/native_activity.cpp)
  target_link_libraries(obsidian PRIVATE obsidian_game obsidian_render obsidian_ui log android)
else()
  add_executable(obsidian src/main.cpp src/platform/X11Window.cpp)
  target_link_libraries(obsidian PRIVATE obsidian_game obsidian_render obsidian_ui ${CMAKE_DL_LIBS})

  if(OBSIDIAN_BUILD_TESTS)
    add_executable(obsidian_tests tests/main.cpp)
    target_link_libraries(obsidian_tests PRIVATE obsidian_game obsidian_render)
    add_test(NAME obsidian_tests COMMAND obsidian_tests)
    enable_testing()
  endif()
  if(OBSIDIAN_BUILD_BENCH)
    add_executable(obsidian_bench bench/main.cpp)
    target_link_libraries(obsidian_bench PRIVATE obsidian_world obsidian_render obsidian_net)
  endif()
endif()
