cmake_minimum_required(VERSION 3.28)
project(LiDAR_DataACQ VERSION 3.3.2 LANGUAGES CXX)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR "Use an out-of-source build directory.")
endif()

# The HTTP application is built separately from board/workbench on its target
# Linux toolchain. The root build validates the shared native Core boundary.
enable_testing()
add_subdirectory(tests/module-boundaries)
