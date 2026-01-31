#
# Hyper-V display miniport driver.
#
hyperv_add_driver(hvdispm
  driver.c
  modes.c
  hvdispm.c

  hvdispm.rc
)

#
# Link to main VMBus driver and video miniport driver.
#
target_link_libraries(hvdispm hvvmbus videoprt)
