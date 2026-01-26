cmake_minimum_required(VERSION 3.31 FATAL_ERROR)
project(hyperv_nt)

# Include ntddk module.
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(ntddk)
include(hyperv)

# Common include directory.
include_directories(${CMAKE_SOURCE_DIR}/src/include)

# Drivers.
add_subdirectory(src/vmbus)
add_subdirectory(src/mouse)
add_subdirectory(src/network)
