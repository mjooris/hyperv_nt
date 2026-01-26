
set(HYPERV_COMPILE_FLAGS
  "/GR-" # Disables RTTI
  "/GS-" # Disable buffer security checks
  "/Gz"
  "/FI${NTDDK_ADDITIONAL_FLAGS_FILE}" # Include file to disable RTC
  "/Oi" # Enable intrinsic functions
  "/W3" # Warning level 3
  "/WX" # Treat warnings as errors
 # "/O1"
)

#
# DLL linker flags.
#
set(HYPERV_DLL_LINK_FLAGS
  "/MANIFEST:NO"      # No SxS manifest for drivers
  "/OPT:ICF"          # Optimize COMDAT
  "/OPT:REF"          # Optimize away unreferenced functions
  "/INCREMENTAL:NO"   # No incremental linking
  "/NODEFAULTLIB"     # Don't link in the default CRT libraries
  "/NOENTRY"          # No entry point.
  "/DYNAMICBASE:NO"   # No dynamic base.
  "/NXCOMPAT:NO"      # No NX compatibility.
  "/VERSION:1.0"
  "/DEBUG:NONE"       
)

#
# Get powershell.
#
find_program(POWERSHELL_EXECUTABLE powershell)

#
# Userspace DLL target.
#
function(hyperv_add_library _target)
  cmake_parse_arguments(HYPERV "" "" "" ${ARGN})

  add_library(${_target} SHARED ${HYPERV_UNPARSED_ARGUMENTS})

  target_compile_options(${_target} PRIVATE "${HYPERV_COMPILE_FLAGS}")
  target_link_options(${_target} PRIVATE "${HYPERV_DLL_LINK_FLAGS}")

  add_custom_command(
    TARGET ${_target} POST_BUILD
    COMMAND ${POWERSHELL_EXECUTABLE} -ExecutionPolicy Bypass -File "${CMAKE_SOURCE_DIR}/scripts/patch_exe_os_version.ps1" $<TARGET_FILE:${_target}>
  )
endfunction()
