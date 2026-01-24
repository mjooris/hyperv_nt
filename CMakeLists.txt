cmake_minimum_required(VERSION 3.31 FATAL_ERROR)
project(hyperv_nt)

# Include ntddk module.
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(ntddk)

# Common include directory.
include_directories(${CMAKE_SOURCE_DIR}/include)

# Driver projects.
add_subdirectory(hvvmbus)
add_subdirectory(hvic)
add_subdirectory(hvmouse)
add_subdirectory(hvnet)
