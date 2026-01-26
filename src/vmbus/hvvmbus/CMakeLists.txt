#
# Hyper-V VMBus driver.
#
hyperv_add_driver(hvvmbus
  # VMBus core.
  hvvmbus.c
  hypercall.c
  synic.c
  util.c
  vmbus.c
  vmbus_chan.c
  vmbus_chan_priv.c
  vmbus_priv.c

  # Integration components.
  ic/heartbeat.c
  ic/hvic.c

  # Resource file.
  hvvmbus.rc
)

#
# Enable exports for other drivers to use
#
set_property(TARGET hvvmbus PROPERTY ENABLE_EXPORTS TRUE)
target_compile_definitions(hvvmbus PRIVATE HVVMBUS_EXPORT_API)
