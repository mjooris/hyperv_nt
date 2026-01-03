//
// hvhid.h
// Hyper-V HID mouse driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_HID_
#define _HV_HID_

#include <ntddk.h>
#include <kbdmou.h>

#include "hvdrv.h"
#include "vmbus.h"
#include "hyperv_hid.h"

#define HV_HID_RING_SIZE      0x8000
#define HV_HID_BUFFER_SIZE    256
#define HV_HID_TIMEOUT        (-(10 * 1000 * 20000))

#define HV_HID_PROTO_REQUEST_TRANS_ID   0xCAFECAFE

typedef struct {
  // Pointer to the driver object.
  PDRIVER_OBJECT  DriverObject;
  // Pointer to HID device object.
  PDEVICE_OBJECT  DeviceObject;
  // Pointer to parent VMBus device object.
  PDEVICE_OBJECT  VmbusDeviceObject;
  // Pointer to VMBus channel data
  PHVCHANNEL_DATA ChannelData;

  // Packet buffer.
  PVOID           PacketBuffer;
  // Packet buffer length.
  ULONG           PacketBufferLength;

  // Protocol response.
  HV_HID_MESSAGE_PROTOCOL_RESPONSE  ProtocolResponse;
  // Protocol response event.
  KEVENT                            ProtocolResponseEvent;
  // Timeout for ProtocolResponseEvent.
  LARGE_INTEGER                     ProtocolResponseEventTimeout;

  // Initial device info.
  PHV_HID_MESSAGE_INITIAL_DEVICE_INFO InitialDeviceInfo;
  // Initial device info event.
  KEVENT                              InitialDeviceInfoEvent;
  // Timeout for DeviceInfoEvent.
  LARGE_INTEGER                       InitialDeviceInfoEventTimeout;

  // Connection to mouse class driver.
  CONNECT_DATA      MouseClassConnection;
  // Mouse enable count from mouse class.
  ULONG             MouseEnableCount;
  // Mouse data to be passed to mouse class driver callback.
  MOUSE_INPUT_DATA  MouseData;
  // Last button states.
  UCHAR             LastButtons;
} HV_HID_DATA, *PHV_HID_DATA;

/// @brief Callback function invoked when new mouse packets get received.
/// @param ChannelData A pointer to the VMBus channel data.
/// @param HidData A pointer to the HID driver state.
VOID
HvpHidChannelCallback(
  IN PHVCHANNEL_DATA  ChannelData,
  IN PHV_HID_DATA     HidData
  );

/// @brief Connects to the Hyper-V HID mouse service
/// @param HidData A pointer to the HID driver state.
/// @return A status code indicating the function result.
NTSTATUS
HvpHidConnect(
  IN OUT PHV_HID_DATA HidData
  );

/// @brief Initializes the Hyper-V HID mouse driver.
/// @param HidData A pointer to the HID driver state.
/// @param RegistryPath The registry path for this driver.
/// @return A status code indicating the function result.
NTSTATUS
HvpHidInitialize(
  IN OUT PHV_HID_DATA     HidData,
  IN     PUNICODE_STRING  RegistryPath
  );

/// @brief Dispatch function for create/close requests.
/// @param DeviceObject A pointer to the device object.
/// @param Irp A pointer to the I/O request packet.
/// @return Always returns STATUS_SUCCESS.
NTSTATUS
HvHidDispatchCreateClose(
  IN PDEVICE_OBJECT DeviceObject,
  IN PIRP           Irp
  );

/// @brief Dispatch function for internal device control requests.
/// @param DeviceObject A pointer to the device object.
/// @param Irp A pointer to the I/O request packet.
/// @return A status code indicating the function result.
NTSTATUS
HvHidDispatchInternalDeviceControl(
  IN PDEVICE_OBJECT DeviceObject,
  IN PIRP           Irp
  );

/// @brief Hyper-V HID mouse driver entry point.
/// @param DriverObject A pointer to the driver object.
/// @param RegistryPath The registry path for this driver.
/// @return STATUS_SUCCESS if the driver was successfully initialized.
NTSTATUS
DriverEntry(
  IN PDRIVER_OBJECT   DriverObject,
  IN PUNICODE_STRING  RegistryPath
  );

#endif
