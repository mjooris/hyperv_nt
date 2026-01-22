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
  // VMBus channel handle.
  HV_HANDLE       ChannelHandle;
  // Debug enabled.
  BOOLEAN         DebugPrint;

  // Packet buffer.
  PVOID           PacketBuffer;
  // Packet buffer length.
  ULONG           PacketBufferLength;

  // Current message version.
  VMBUS_VERSION   MessageVersion;
} HV_HEARTBEAT_DATA, *PHV_HEARTBEAT_DATA;

#if DBG
#define HvHeartbeatDbgPrint(heartbeatData, fmt, ...) { \
  if (heartbeatData->DebugPrint) { HvDbgPrint(fmt, ##__VA_ARGS__) } \
}
#else
#define HvHeartbeatDbgPrint(heartbeatData, fmt, ...)
#endif

/// @brief Callback function invoked when new heartbeat packets get received.
/// @param ChannelHandle The VMBus channel handle.
/// @param HeartbeatData A pointer to the heartbeat driver state.
VOID
HvpHeartbeatChannelCallback(
  IN HV_HANDLE          ChannelHandle,
  IN PHV_HEARTBEAT_DATA HeartbeatData
  );

/// @brief Initializes the Hyper-V heartbeat driver.
/// @param DriverObject A pointer to the driver object.
/// @param RegistryPath The registry path for this driver.
/// @param VmbusDeviceObject A pointer to the VMBus device object.
/// @return A status code indicating the function result.
NTSTATUS
HvpHeartbeatInitialize(
  IN PDRIVER_OBJECT   DriverObject,
  IN PUNICODE_STRING  RegistryPath,
  IN PDEVICE_OBJECT   VmbusDeviceObject
  );

#endif
