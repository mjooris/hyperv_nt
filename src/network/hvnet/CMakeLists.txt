#
# Hyper-V network driver.
#
hyperv_add_driver(hvnet
  hvnet.c
  hvnet_priv.c
  hvnet_rndis.c

  hvnet.rc
)

#
# Link to main VMBus driver and NDIS.
#
target_link_libraries(hvnet hvvmbus ndis)
add_compile_definitions("NDIS_MINIPORT_DRIVER=1,BINARY_COMPATIBLE=0")
