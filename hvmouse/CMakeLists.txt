# Hyper-V mouse driver.
ntddk_add_driver(hvmouse
  src/hvmouse.c
  )

target_link_libraries(hvmouse hvvmbus)
