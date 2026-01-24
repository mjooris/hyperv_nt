# Hyper-V VMBus driver.
ntddk_add_driver(hvvmbus
  # VMBus core.
  src/hvvmbus.c
  src/hypercall.c
  src/synic.c
  src/util.c
  src/vmbus.c
  src/vmbus_chan.c
  src/vmbus_chan_priv.c
  src/vmbus_priv.c

  # Integration components.
  src/ic/heartbeat.c
  src/ic/hvic.c
  )

# Enable exports for other drivers to use
set_property(TARGET hvvmbus PROPERTY ENABLE_EXPORTS TRUE)
target_compile_definitions(hvvmbus PRIVATE HVVMBUS_EXPORT_API)
