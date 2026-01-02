//
// vmbuslib_priv.c
// Hyper-V VMBus driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvvmbus.h"

PHVVMBUS_DATA
HvpVmbusGetVmbusData(
  IN  PDEVICE_OBJECT  DeviceObject
  )
{
  if (DeviceObject->DeviceType != FILE_DEVICE_HVVMBUS) {
    return NULL;
  }
  return (PHVVMBUS_DATA) DeviceObject->DeviceExtension;
}

PHVVMBUS_CHANNEL_DATA
HvpVmbusChannelGetVmbusChannelData(
  IN  PDEVICE_OBJECT  DeviceObject
  )
{
  if (DeviceObject->DeviceType != FILE_DEVICE_HVCHANNEL) {
    return NULL;
  }
  return (PHVVMBUS_CHANNEL_DATA) DeviceObject->DeviceExtension;
}
