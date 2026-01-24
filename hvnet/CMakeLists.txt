# Hyper-V network driver.
ntddk_add_driver(hvnet
  src/hvnet.c
  src/hvnet_priv.c
  src/hvnet_rndis.c
  )

target_link_libraries(hvnet hvvmbus ndis)
add_compile_definitions("NDIS_MINIPORT_DRIVER=1,BINARY_COMPATIBLE=0")
