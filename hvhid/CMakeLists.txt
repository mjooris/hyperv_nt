# Hyper-V HID mouse driver.
ntddk_add_driver(hvhid
  src/hvhid.c
  )

target_link_libraries(hvhid hvvmbus)
