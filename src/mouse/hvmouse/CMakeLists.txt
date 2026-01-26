# Hyper-V mouse driver.
ntddk_add_driver(hvmouse
  hvmouse.c
  )

target_link_libraries(hvmouse hvvmbus)
