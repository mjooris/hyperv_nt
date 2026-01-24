#
# Based on https://github.com/SergiusTheBest/FindWDK.
# Redistribution and use is allowed under the OSI-approved 3-clause BSD license.
# Copyright (c) 2018 Sergey Podobry (sergey.podobry at gmail.com). All rights reserved.
#

set(NTDDK_WINVER "0x0351" CACHE STRING "Default WINVER for NTDDK targets")
set(NTDDK_INC "${CMAKE_SOURCE_DIR}/ddk/nt4_ddk/inc" CACHE STRING "")
set(NTDDK_LIB "${CMAKE_SOURCE_DIR}/ddk/nt4_ddk/lib_i386" CACHE STRING "")

set(NTDDK_ADDITIONAL_FLAGS_FILE "${CMAKE_CURRENT_BINARY_DIR}${CMAKE_FILES_DIRECTORY}/wdkflags.h")
file(WRITE ${NTDDK_ADDITIONAL_FLAGS_FILE} "#pragma runtime_checks(\"suc\", off)")

set(NTDDK_COMPILE_FLAGS
  "/GR-" # Disables RTTI
  "/Gz" # Use __stdcall calling convention
  "/GS-" # Disable buffer security checks
  "/FI${NTDDK_ADDITIONAL_FLAGS_FILE}" # Include file to disable RTC
  "/Oi" # Enable intrinsic functions
  "/W3" # Warning level 3
  "/WX" # Treat warnings as errors
  )

string(CONCAT NTDDK_LINK_FLAGS
  "/MANIFEST:NO " # No SxS manifest for drivers
  "/DRIVER " # Windows NT kernel driver
  "/OPT:ICF " # Optimize COMDAT
  "/OPT:REF " # Optimize away unreferenced functions
  "/INCREMENTAL:NO " # No incremental linking
  "/SUBSYSTEM:NATIVE,5.01 " # Earliest subsystem supported by current MSVC
  "/MERGE:_TEXT=.text;_PAGE=PAGE "
  "/NODEFAULTLIB " # Don't link in the default CRT libraries
  "/ENTRY:DriverEntry " # DriverEntry is the entrypoint for NT drivers
  "/BASE:0x10000 " # Default base address for NT drivers
  )

set(NTDDK_COMPILE_DEFINITIONS "_X86_=1;i386=1;STD_CALL;WINNT=1")
set(NTDDK_COMPILE_DEFINITIONS_DEBUG "DBG=1")

function(ntddk_add_driver _target)
  cmake_parse_arguments(NTDDK "" "" "" ${ARGN})

  add_executable(${_target} ${NTDDK_UNPARSED_ARGUMENTS})

  set_target_properties(${_target} PROPERTIES SUFFIX ".sys")
  set_target_properties(${_target} PROPERTIES COMPILE_OPTIONS "${NTDDK_COMPILE_FLAGS}")
  set_target_properties(${_target} PROPERTIES COMPILE_DEFINITIONS
    "${NTDDK_COMPILE_DEFINITIONS};$<$<CONFIG:Debug>:${NTDDK_COMPILE_DEFINITIONS_DEBUG}>;_WIN32_WINNT=${NTDDK_WINVER}"
  )
  set_target_properties(${_target} PROPERTIES LINK_FLAGS "${NTDDK_LINK_FLAGS}")

  target_include_directories(${_target} SYSTEM PRIVATE "${NTDDK_INC}")
  target_link_directories(${_target} PRIVATE "${NTDDK_LIB}")
  target_link_libraries(${_target} NTOSKRNL HAL)
endfunction()

function(ntddk_add_obj_library _target)
  cmake_parse_arguments(NTDDK "" "" "" ${ARGN})

  add_library(${_target} OBJECT ${NTDDK_UNPARSED_ARGUMENTS})

  set_target_properties(${_target} PROPERTIES COMPILE_OPTIONS "${NTDDK_COMPILE_FLAGS}")
  set_target_properties(${_target} PROPERTIES COMPILE_DEFINITIONS
    "${NTDDK_COMPILE_DEFINITIONS};$<$<CONFIG:Debug>:${NTDDK_COMPILE_DEFINITIONS_DEBUG}>;_WIN32_WINNT=${NTDDK_WINVER}"
  )

  target_include_directories(${_target} SYSTEM PRIVATE "${NTDDK_INC}")
endfunction()
  