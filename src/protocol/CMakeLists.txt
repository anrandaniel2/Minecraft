add_library(obsidian_protocol STATIC
    src/batch.cpp
)
target_include_directories(obsidian_protocol PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(obsidian_protocol PUBLIC obsidian_core)
target_compile_options(obsidian_protocol PRIVATE -Wall -Wextra)
