#
# Hyper-V mouse driver.
#
hyperv_add_driver(hvmouse
  hvmouse.c

  hvmouse.rc
)

#
# Link to main VMBus driver.
#
target_link_libraries(hvmouse hvvmbus)
