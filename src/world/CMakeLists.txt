add_library(obsidian_world STATIC
    src/subchunk.cpp
)
target_include_directories(obsidian_world PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(obsidian_world PUBLIC obsidian_core)
target_compile_options(obsidian_world PRIVATE -Wall -Wextra)
