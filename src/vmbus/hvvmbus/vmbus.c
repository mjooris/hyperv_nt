//
// vmbus.c
// Hyper-V VMBus driver for Windows NT
//
// VMBus API functions
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvvmbus.h"

HYPERV_API
NTSTATUS
HvVmbusGetDeviceObject(
  OUT PDEVICE_OBJECT *VmbusDeviceObject
  )
{
  UNICODE_STRING  unicodeDeviceName;
  PFILE_OBJECT    fileObject;
  NTSTATUS        ntStatus;

  // Get pointer to VMBus device object.
  RtlInitUnicodeString(&unicodeDeviceName, HV_VMBUS_NT_DEVICE_NAME);
  ntStatus = IoGetDeviceObjectPointer(
    &unicodeDeviceName,
    FILE_READ_ATTRIBUTES,
    &fileObject,
    VmbusDeviceObject
  );

  if (NT_SUCCESS(ntStatus)) {
    if (fileObject != NULL) {
      ObDereferenceObject(fileObject);
    }
  }

  return ntStatus;
}

HYPERV_API
NTSTATUS
HvVmbusGetNextChannel(
  IN     PDEVICE_OBJECT VmbusDeviceObject,
  IN     PHV_GUID       ChannelType,
  IN OUT PULONG         ChannelId,
     OUT PHV_HANDLE     ChannelHandle
  )
{
  PHVVMBUS_DATA   vmbusData;
  PHVCHANNEL_DATA channelData;
  KIRQL           irql;

  vmbusData = HvpVmbusGetVmbusData(VmbusDeviceObject);
  if (vmbusData == NULL) {
    return STATUS_INVALID_DEVICE_REQUEST;
  }

  HvDebugPrint(1, "Start channel ID: %u, matching type: %08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
    *ChannelId, ChannelType->Data1, ChannelType->Data2, ChannelType->Data3,
    ChannelType->Data4[0], ChannelType->Data4[1], ChannelType->Data4[2], ChannelType->Data4[3],
    ChannelType->Data4[4], ChannelType->Data4[5], ChannelType->Data4[6], ChannelType->Data4[7]
  );

  //
  // Search for the next matching channel.
  //
  channelData = NULL;
  KeAcquireSpinLock(&vmbusData->ChannelMapLock, &irql);
  for (ULONG i = *ChannelId; i < ARRSIZE(vmbusData->ChannelMap); i++) {
    if ((vmbusData->ChannelMap[i] != NULL) &&
      (RtlCompareMemory(&vmbusData->ChannelMap[i]->ChannelType, ChannelType, sizeof (*ChannelType)) == sizeof (*ChannelType))) {
      channelData = vmbusData->ChannelMap[i];
      break;
    }
  }
  KeReleaseSpinLock(&vmbusData->ChannelMapLock, irql);

  if (channelData == NULL) {
    return STATUS_NOT_FOUND;
  }
  HvDebugPrint(1, "Found channel %u data 0x%X", channelData->ChannelId, channelData);

  *ChannelHandle = (HV_HANDLE) channelData;
  *ChannelId     = channelData->ChannelId;
  return STATUS_SUCCESS;
}

HYPERV_API
NTSTATUS
HvVmbusGetChannelInstance(
  IN     PDEVICE_OBJECT VmbusDeviceObject,
  IN     PHV_GUID       ChannelType,
  IN     PHV_GUID       ChannelInstanceId,
     OUT PHV_HANDLE     ChannelHandle
  )
{
  PHVVMBUS_DATA   vmbusData;
  PHVCHANNEL_DATA channelData;
  KIRQL           irql;

  vmbusData = HvpVmbusGetVmbusData(VmbusDeviceObject);
  if (vmbusData == NULL) {
    return STATUS_INVALID_DEVICE_REQUEST;
  }

  HvDebugPrint(1, "Get channel type: %08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
    ChannelType->Data1, ChannelType->Data2, ChannelType->Data3,
    ChannelType->Data4[0], ChannelType->Data4[1], ChannelType->Data4[2], ChannelType->Data4[3],
    ChannelType->Data4[4], ChannelType->Data4[5], ChannelType->Data4[6], ChannelType->Data4[7]
  );
  HvDebugPrint(1, "Get channel inst: %08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
    ChannelInstanceId->Data1, ChannelInstanceId->Data2, ChannelInstanceId->Data3,
    ChannelInstanceId->Data4[0], ChannelInstanceId->Data4[1], ChannelInstanceId->Data4[2], ChannelInstanceId->Data4[3],
    ChannelInstanceId->Data4[4], ChannelInstanceId->Data4[5], ChannelInstanceId->Data4[6], ChannelInstanceId->Data4[7]
  );

  //
  // Search for channel matching the type and instance.
  //
  channelData = NULL;
  KeAcquireSpinLock(&vmbusData->ChannelMapLock, &irql);
  for (ULONG i = 0; i < ARRSIZE(vmbusData->ChannelMap); i++) {
    if ((vmbusData->ChannelMap[i] != NULL) &&
      (RtlCompareMemory(&vmbusData->ChannelMap[i]->ChannelType, ChannelType, sizeof (*ChannelType)) == sizeof (*ChannelType)) &&
      (RtlCompareMemory(&vmbusData->ChannelMap[i]->InstanceId, ChannelInstanceId, sizeof (*ChannelInstanceId)) == sizeof (*ChannelInstanceId))) {
      channelData = vmbusData->ChannelMap[i];
      break;
    }
  }
  KeReleaseSpinLock(&vmbusData->ChannelMapLock, irql);

  if (channelData == NULL) {
    return STATUS_NOT_FOUND;
  }
  HvDebugPrint(1, "Found channel %u data 0x%X", channelData->ChannelId, channelData);

  *ChannelHandle = (HV_HANDLE) channelData;
  return STATUS_SUCCESS;
}

HYPERV_API
NTSTATUS
HvVmbusGetVersion(
  IN  PDEVICE_OBJECT  VmbusDeviceObject,
  OUT PVMBUS_VERSION  Version
  )
{
  PHVVMBUS_DATA vmbusData;

  vmbusData = HvpVmbusGetVmbusData(VmbusDeviceObject);
  if (vmbusData == NULL) {
    return STATUS_INVALID_DEVICE_REQUEST;
  }

  *Version = vmbusData->VmbusVersion;
  return STATUS_SUCCESS;
}
