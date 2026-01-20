//
// hvmouse.h
// Hyper-V mouse driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_MOUSE_
#define _HV_MOUSE_

#include <ntddk.h>
#include <kbdmou.h>

#include "hvdrv.h"
#include "vmbus.h"
#include "hyperv_hid.h"

#define HV_MOUSE_RING_SIZE        0x8000
#define HV_MOUSE_BUFFER_SIZE      256
#define HV_MOUSE_TIMEOUT          10000

#define HV_MOUSE_PROTO_REQUEST_TRANS_ID   0xCAFECAFE

typedef struct {
  // Pointer to the driver object.
  PDRIVER_OBJECT  DriverObject;
  // Pointer to HID device object.
  PDEVICE_OBJECT  DeviceObject;
  // Pointer to parent VMBus device object.
  PDEVICE_OBJECT  VmbusDeviceObject;
  // Pointer to VMBus channel data
  PHVCHANNEL_DATA ChannelData;
  // Debugging level.
  ULONG           DebugLevel;

  // Packet buffer.
  PVOID           PacketBuffer;
  // Packet buffer length.
  ULONG           PacketBufferLength;

  // Protocol response.
  HV_HID_MESSAGE_PROTOCOL_RESPONSE  ProtocolResponse;
  // Protocol response event.
  HV_EVENT                          ProtocolResponseEvent;

  // Initial device info.
  PHV_HID_MESSAGE_INITIAL_DEVICE_INFO InitialDeviceInfo;
  // Initial device info event.
  HV_EVENT                            InitialDeviceInfoEvent;

  // Connection to mouse class driver.
  CONNECT_DATA      MouseClassConnection;
  // Mouse enable count from mouse class.
  ULONG             MouseEnableCount;
  // Mouse data to be passed to mouse class driver callback.
  MOUSE_INPUT_DATA  InputData;
  // Last button states.
  UCHAR             LastButtons;
} HV_MOUSE_DATA, *PHV_MOUSE_DATA;

#define HV_MOUSE_DBG_ALL    0
#define HV_MOUSE_DBG_INIT   BIT0
#define HV_MOUSE_DBG_BTNS   BIT1
#define HV_MOUSE_DBG_XY     BIT2

#if DBG
#define HvMouseDbgPrint(mouseData, level, fmt, ...) { \
  if ((level == HV_MOUSE_DBG_ALL) || (mouseData->DebugLevel & level)) { HvDbgPrint(fmt, ##__VA_ARGS__) } \
}
#else
#define HvMouseDbgPrint(mouseData, level, fmt, ...)
#endif

/// @brief Callback function invoked when new mouse packets get received.
/// @param ChannelData A pointer to the VMBus channel data.
/// @param MouseData A pointer to the mouse driver state.
VOID
HvpMouseChannelCallback(
  IN PHVCHANNEL_DATA  ChannelData,
  IN PHV_MOUSE_DATA   MouseData
  );

/// @brief Connects to the Hyper-V mouse service.
/// @param MouseData A pointer to the mouse driver state.
/// @return A status code indicating the function result.
NTSTATUS
HvpMouseConnect(
  IN OUT PHV_MOUSE_DATA MouseData
  );

/// @brief Initializes the Hyper-V mouse driver.
/// @param MouseData A pointer to the mouse driver state.
/// @param RegistryPath The registry path for this driver.
/// @return A status code indicating the function result.
NTSTATUS
HvpMouseInitialize(
  IN OUT PHV_MOUSE_DATA   MouseData,
  IN     PUNICODE_STRING  RegistryPath
  );

/// @brief Gets the driver parameters from the registry
/// @param MouseData A pointer to the mouse driver state.
/// @param RegistryPath The registry path for this driver.
/// @return A status code indicating the function result.
NTSTATUS
HvpMouseQueryParameters(
  IN OUT PHV_MOUSE_DATA   MouseData,
  IN     PUNICODE_STRING  RegistryPath
  );

/// @brief Dispatch function for create/close requests.
/// @param DeviceObject A pointer to the device object.
/// @param Irp A pointer to the I/O request packet.
/// @return Always returns STATUS_SUCCESS.
NTSTATUS
HvMouseDispatchCreateClose(
  IN PDEVICE_OBJECT DeviceObject,
  IN PIRP           Irp
  );

/// @brief Dispatch function for internal device control requests.
/// @param DeviceObject A pointer to the device object.
/// @param Irp A pointer to the I/O request packet.
/// @return A status code indicating the function result.
NTSTATUS
HvMouseDispatchInternalDeviceControl(
  IN PDEVICE_OBJECT DeviceObject,
  IN PIRP           Irp
  );

/// @brief Hyper-V mouse driver entry point.
/// @param DriverObject A pointer to the driver object.
/// @param RegistryPath The registry path for this driver.
/// @return STATUS_SUCCESS if the driver was successfully initialized.
NTSTATUS
DriverEntry(
  IN PDRIVER_OBJECT   DriverObject,
  IN PUNICODE_STRING  RegistryPath
  );

#endif
