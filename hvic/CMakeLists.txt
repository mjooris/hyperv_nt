# Hyper-V Integration Components driver.
ntddk_add_driver(hvic
  src/heartbeat.c
  src/hvic.c
  )

target_link_libraries(hvic hvvmbus)
