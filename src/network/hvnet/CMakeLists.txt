#
# Hyper-V network driver.
#
hyperv_add_driver(hvnet
  src/hvnet.c
  src/hvnet_priv.c
  src/hvnet_rndis.c
)

#
# Link to main VMBus driver and NDIS.
#
target_link_libraries(hvnet hvvmbus ndis)
add_compile_definitions("NDIS_MINIPORT_DRIVER=1,BINARY_COMPATIBLE=0")
