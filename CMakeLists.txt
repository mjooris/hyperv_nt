#
# Hyper-V drivers for Windows NT cmake configuration.
#
# Copyright (c) 2026 John Davis
#

cmake_minimum_required(VERSION 3.31 FATAL_ERROR)
project(hyperv_nt)

# Include cmake modules.
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(hyperv)

#
# Common include directory.
#
include_directories(${CMAKE_SOURCE_DIR}/src/include)

#
# Output to common bin directory.
#
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

#
# Drivers.
#
add_subdirectory(src/vmbus)
add_subdirectory(src/display)
add_subdirectory(src/mouse)
add_subdirectory(src/network)
