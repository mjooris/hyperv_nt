# Hyper-V VMBus driver.
ntddk_add_driver(hvic
  src/hvic.c
  )

target_link_libraries(hvic hvvmbus)
