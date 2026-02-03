#
# Based on https://github.com/SergiusTheBest/FindWDK.
# Redistribution and use is allowed under the OSI-approved 3-clause BSD license.
# Copyright (c) 2018 Sergey Podobry (sergey.podobry at gmail.com). All rights reserved.
#

set(HYPERV_WINVER "0x0350" CACHE STRING "Default WINVER NT 3.50 for Hyper-V targets")
set(HYPERV_MSVC_INC "${CMAKE_SOURCE_DIR}/sdk-ddk/msvc420/inc" CACHE STRING "")
set(HYPERV_NT35_DDK_INC "${CMAKE_SOURCE_DIR}/sdk-ddk/nt35_ddk/inc" CACHE STRING "")
set(HYPERV_NT35_DDK_LIB "${CMAKE_SOURCE_DIR}/sdk-ddk/nt35_ddk/lib_i386" CACHE STRING "")
set(HYPERV_NT351_DDK_INC "${CMAKE_SOURCE_DIR}/sdk-ddk/nt351_ddk/inc" CACHE STRING "")
set(HYPERV_NT351_SDK_INC "${CMAKE_SOURCE_DIR}/sdk-ddk/nt351_sdk/inc" CACHE STRING "")
set(HYPERV_NT351_DDK_LIB "${CMAKE_SOURCE_DIR}/sdk-ddk/nt351_ddk/lib_i386" CACHE STRING "")
set(HYPERV_NT351_SDK_LIB "${CMAKE_SOURCE_DIR}/sdk-ddk/nt351_sdk/lib_i386" CACHE STRING "")
set(HYPERV_NT4_DDK_INC "${CMAKE_SOURCE_DIR}/sdk-ddk/nt4_ddk/inc" CACHE STRING "")
set(HYPERV_NT4_SDK_INC "${CMAKE_SOURCE_DIR}/sdk-ddk/nt4_sdk/inc" CACHE STRING "")
set(HYPERV_NT4_DDK_LIB "${CMAKE_SOURCE_DIR}/sdk-ddk/nt4_ddk/lib_i386" CACHE STRING "")

set(HYPERV_ADDITIONAL_FLAGS_FILE "${CMAKE_CURRENT_BINARY_DIR}${CMAKE_FILES_DIRECTORY}/rtcflags.h")
file(WRITE ${HYPERV_ADDITIONAL_FLAGS_FILE} "#pragma runtime_checks(\"suc\", off)")

set(HYPERV_COMPILE_DEFINITIONS "_X86_=1;i386=1;STD_CALL;WINNT=1")
set(HYPERV_COMPILE_DEFINITIONS_DEBUG "DBG=1")

set(HYPERV_COMPILE_FLAGS
  "/arch:IA32"  # Force IA32 mode (no SSE, etc)
  "/X"    # Do not use system headers.
  "/GR-"  # Disables RTTI
  "/Gz"   # Use __stdcall calling convention
  "/GS-"  # Disable buffer security checks
  "/Oi"   # Enable intrinsic functions
  "/W3"   # Warning level 3
  "/WX"   # Treat warnings as errors
  "/FI${HYPERV_ADDITIONAL_FLAGS_FILE}" # Include file to disable RTC
)

string(REGEX REPLACE "/RTC(su|[1su])" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
string(REGEX REPLACE "/RTC(su|[1su])" "" CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG}")

#
# Driver linker flags.
#
set(HYPERV_SYS_LINK_FLAGS
  "/MANIFEST:NO"            # No SxS manifest for drivers
  "/DRIVER"                 # Windows NT kernel driver
  "/OPT:ICF"                # Optimize COMDAT
  "/OPT:REF"                # Optimize away unreferenced functions
  "/INCREMENTAL:NO"         # No incremental linking
  "/SUBSYSTEM:NATIVE,5.01"  # Link as native binary
  "/SAFESEH:NO"
  "/MERGE:_TEXT=.text"
  "/MERGE:_PAGE=PAGE"
  "/NODEFAULTLIB"           # Don't link in the default CRT libraries
  "/ENTRY:DriverEntry"      # DriverEntry is the entrypoint for NT drivers
  "/BASE:0x10000"           # Default base address for NT drivers
)

#
# Display driver linker flags.
#
set(HYPERV_NT4_DISPLAY_DRIVER_LINK_FLAGS
  "/MANIFEST:NO"            # No SxS manifest for drivers
  "/OPT:ICF"                # Optimize COMDAT
  "/OPT:REF"                # Optimize away unreferenced functions
  "/INCREMENTAL:NO"         # No incremental linking
  "/SUBSYSTEM:NATIVE,5.01"  # Link as native binary
  "/SAFESEH:NO"
  "/NODEFAULTLIB"           # Don't link in the default CRT libraries
  "/ENTRY:DrvEnableDriver"  # DrvEnableDriver is the entry point for NT4 display drivers.
  "/DYNAMICBASE:NO"         # No dynamic base.
  "/NXCOMPAT:NO"            # No NX compatibility.
  "/BASE:0x62200000"        # Default base address
)

#
# Display driver linker flags.
#
set(HYPERV_NT3_DISPLAY_DRIVER_LINK_FLAGS
  "/MANIFEST:NO"            # No SxS manifest for drivers
  "/OPT:ICF"                # Optimize COMDAT
  "/OPT:REF"                # Optimize away unreferenced functions
  "/INCREMENTAL:NO"         # No incremental linking
  "/SUBSYSTEM:NATIVE,5.01"  # Link as native binary
  "/SAFESEH:NO"
  "/NODEFAULTLIB"           # Don't link in the default CRT libraries
  "/NOENTRY"                # No entry point.
  "/DYNAMICBASE:NO"         # No dynamic base.
  "/NXCOMPAT:NO"            # No NX compatibility.
  "/BASE:0x62200000"        # Default base address
)

#
# DLL linker flags.
#
set(HYPERV_DLL_LINK_FLAGS
  "/MANIFEST:NO"      # No SxS manifest for drivers
  "/OPT:ICF"          # Optimize COMDAT
  "/OPT:REF"          # Optimize away unreferenced functions
  "/INCREMENTAL:NO"   # No incremental linking
  "/SAFESEH:NO"
  "/NODEFAULTLIB"     # Don't link in the default CRT libraries
  "/NOENTRY"          # No entry point.
  "/DYNAMICBASE:NO"   # No dynamic base.
  "/NXCOMPAT:NO"      # No NX compatibility.
  "/DEBUG:NONE"       
)

#
# Get powershell.
#
find_program(POWERSHELL_EXECUTABLE powershell)

#
# Kernel driver target.
#
function(hyperv_add_driver _target)
  cmake_parse_arguments(HYPERV "" "" "" ${ARGN})

  add_executable(${_target} ${HYPERV_UNPARSED_ARGUMENTS})

  target_include_directories(${_target} SYSTEM PRIVATE "${HYPERV_NT35_DDK_INC}")
  target_include_directories(${_target} SYSTEM PRIVATE "${HYPERV_MSVC_INC}")

  set_target_properties(${_target} PROPERTIES SUFFIX ".sys")
  target_compile_options(${_target} PRIVATE "${HYPERV_COMPILE_FLAGS}")
  set_target_properties(${_target} PROPERTIES COMPILE_DEFINITIONS
    "${HYPERV_COMPILE_DEFINITIONS};$<$<CONFIG:Debug>:${HYPERV_COMPILE_DEFINITIONS_DEBUG}>;_WIN32_WINNT=${HYPERV_WINVER}"
  )

  target_link_directories(${_target} PRIVATE "${HYPERV_NT35_DDK_LIB}")
  target_link_libraries(${_target} NTOSKRNL HAL)
  target_link_options(${_target} PRIVATE "${HYPERV_SYS_LINK_FLAGS}")
endfunction()

#
# Display driver target (kernel mode for NT4).
#
function(hyperv_add_nt4_display_driver _target)
  cmake_parse_arguments(HYPERV "" "" "" ${ARGN})

  add_library(${_target} SHARED ${HYPERV_UNPARSED_ARGUMENTS})

  target_include_directories(${_target} SYSTEM PRIVATE "${HYPERV_NT4_SDK_INC}")
  target_include_directories(${_target} SYSTEM PRIVATE "${HYPERV_NT4_DDK_INC}")
  target_include_directories(${_target} SYSTEM PRIVATE "${HYPERV_MSVC_INC}")

  target_compile_options(${_target} PRIVATE "${HYPERV_COMPILE_FLAGS}")

  set_target_properties(${_target} PROPERTIES COMPILE_DEFINITIONS
    "${HYPERV_COMPILE_DEFINITIONS};$<$<CONFIG:Debug>:${HYPERV_COMPILE_DEFINITIONS_DEBUG}>;WINVER=0x0400;_WIN32_WINNT=0x0400"
  )

  target_link_directories(${_target} PRIVATE "${HYPERV_NT4_DDK_LIB}")
  target_link_libraries(${_target} WIN32K)
  target_link_options(${_target} PRIVATE "${HYPERV_NT4_DISPLAY_DRIVER_LINK_FLAGS}")
endfunction()

#
# Display driver target (user mode for NT3.x).
#
function(hyperv_add_nt3_display_driver _target)
  cmake_parse_arguments(HYPERV "" "" "" ${ARGN})

  add_library(${_target} SHARED ${HYPERV_UNPARSED_ARGUMENTS})

  target_include_directories(${_target} SYSTEM PRIVATE "${HYPERV_NT351_SDK_INC}")
  target_include_directories(${_target} SYSTEM PRIVATE "${HYPERV_NT351_DDK_INC}")
  target_include_directories(${_target} SYSTEM PRIVATE "${HYPERV_MSVC_INC}")

  target_compile_options(${_target} PRIVATE "${HYPERV_COMPILE_FLAGS}")

  set_target_properties(${_target} PROPERTIES COMPILE_DEFINITIONS
    "${HYPERV_COMPILE_DEFINITIONS};$<$<CONFIG:Debug>:${HYPERV_COMPILE_DEFINITIONS_DEBUG}>;WINVER=${HYPERV_WINVER};_WIN32_WINNT=${HYPERV_WINVER};HV_NT3_DISPLAY_DRV=1"
  )

  target_link_directories(${_target} PRIVATE "${HYPERV_NT351_DDK_LIB}")
  target_link_directories(${_target} PRIVATE "${HYPERV_NT351_SDK_LIB}")
  target_link_libraries(${_target} KERNEL32 WINSRV NTDLL)
  target_link_options(${_target} PRIVATE "${HYPERV_NT3_DISPLAY_DRIVER_LINK_FLAGS}")
endfunction()

#
# Userspace DLL target.
#
function(hyperv_add_library _target)
  cmake_parse_arguments(HYPERV "" "" "" ${ARGN})

  add_library(${_target} SHARED ${HYPERV_UNPARSED_ARGUMENTS})

  target_include_directories(${_target} SYSTEM PRIVATE "${HYPERV_NT351_SDK_INC}")
  target_include_directories(${_target} SYSTEM PRIVATE "${HYPERV_NT35_DDK_INC}")
  target_include_directories(${_target} SYSTEM PRIVATE "${HYPERV_MSVC_INC}")

  target_compile_options(${_target} PRIVATE "${HYPERV_COMPILE_FLAGS}")
  target_link_options(${_target} PRIVATE "${HYPERV_DLL_LINK_FLAGS}")

  # Patch compiled binary with earlier subsystem.
  add_custom_command(
    TARGET ${_target} POST_BUILD
    COMMAND ${POWERSHELL_EXECUTABLE} -ExecutionPolicy Bypass -File "${CMAKE_SOURCE_DIR}/tools/patch_exe_os_version.ps1" $<TARGET_FILE:${_target}>
  )
endfunction()
