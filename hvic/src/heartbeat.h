//
// heartbeat.h
// Hyper-V Heartbeat driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_HEARTBEAT_
#define _HV_HEARTBEAT_

#include "hvic.h"

#define HV_HEARTBEAT_RING_SIZE      (PAGE_SIZE)
#define HV_HEARTBEAT_BUFFER_SIZE    512

typedef struct {
  // Pointer to heartbeat device object.
  PDEVICE_OBJECT  DeviceObject;
  // Pointer to parent VMBus device object.
  PDEVICE_OBJECT  VmbusDeviceObject;
  // Pointer to parent VMBus channel device object.
  PDEVICE_OBJECT  VmbusChannelDeviceObject;

  // Packet buffer.
  PVOID           PacketBuffer;
  // Packet buffer length.
  ULONG           PacketBufferLength;

  // Current message version.
  VMBUS_VERSION   MessageVersion;
} HV_HEARTBEAT_DATA, *PHV_HEARTBEAT_DATA;

/// @brief Hyper-V heartbeat event callback.
/// @param ChannelDeviceObject A pointer to the heartbeat driver context.
/// @param Context2 Not used.
VOID
HvpHeartbeatEventCallback(
  IN  PHV_HEARTBEAT_DATA  HeartbeatData,
  IN  PVOID               Context2
  );

/// @brief Initializes the Hyper-V heartbeat driver.
/// @param DriverObject A pointer to the driver object.
/// @param RegistryPath The registry path for this driver.
/// @param VmbusDeviceObject A pointer to the VMBus device object.
/// @return A status code indicating the function result.
NTSTATUS
HvpHeartbeatInitialize(
  IN  PDRIVER_OBJECT  DriverObject,
  IN  PUNICODE_STRING RegistryPath,
  IN  PDEVICE_OBJECT  VmbusDeviceObject
  );

#endif
