cmake_minimum_required(VERSION 3.22.1)
project(obsidian_android LANGUAGES C CXX)

get_filename_component(OBSIDIAN_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../.." ABSOLUTE)
file(GLOB_RECURSE OBSIDIAN_CORE CONFIGURE_DEPENDS
    "${OBSIDIAN_ROOT}/engine/*.cpp"
    "${OBSIDIAN_ROOT}/renderer/*.cpp"
    "${OBSIDIAN_ROOT}/world/*.cpp"
    "${OBSIDIAN_ROOT}/chunks/*.cpp"
    "${OBSIDIAN_ROOT}/generation/*.cpp"
    "${OBSIDIAN_ROOT}/meshing/*.cpp"
    "${OBSIDIAN_ROOT}/gameplay/*.cpp"
    "${OBSIDIAN_ROOT}/physics/*.cpp"
    "${OBSIDIAN_ROOT}/entities/*.cpp"
    "${OBSIDIAN_ROOT}/inventory/*.cpp"
    "${OBSIDIAN_ROOT}/network/*.cpp"
    "${OBSIDIAN_ROOT}/protocol/*.cpp"
    "${OBSIDIAN_ROOT}/resources/*.cpp"
    "${OBSIDIAN_ROOT}/audio/*.cpp"
    "${OBSIDIAN_ROOT}/ui/*.cpp")

# NativeActivity's entry point and lifecycle/input dispatch are supplied by the
# NDK app glue. Keep the glue in the shared library even though the dynamic
# loader, rather than our C++ code, references ANativeActivity_onCreate.
add_library(native_app_glue STATIC
    "${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c")
target_include_directories(native_app_glue PUBLIC
    "${ANDROID_NDK}/sources/android/native_app_glue")

add_library(obsidian SHARED ${OBSIDIAN_CORE} native_activity.cpp)
target_include_directories(obsidian PRIVATE "${OBSIDIAN_ROOT}")
target_compile_features(obsidian PRIVATE cxx_std_20)
target_compile_options(obsidian PRIVATE -Wall -Wextra -Wpedantic)
find_package(Threads REQUIRED)
find_library(ANDROID_LIBRARY android)
find_library(LOG_LIBRARY log)
target_link_libraries(obsidian PRIVATE
    ${ANDROID_LIBRARY} ${LOG_LIBRARY} ${CMAKE_DL_LIBS} Threads::Threads
    "-Wl,--whole-archive" native_app_glue "-Wl,--no-whole-archive")
