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
  RtlInitUnicodeString(&unicodeDeviceName, HV_VMBUS_ROOT_PATH);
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
HvVmbusGetNextChannelData(
  IN     PDEVICE_OBJECT   VmbusDeviceObject,
  IN     GUID             ChannelType,
  IN OUT PULONG           ChannelId,
     OUT PHVCHANNEL_DATA  *ChannelData
  )
{
  PHVVMBUS_DATA   vmbusData;
  KIRQL           irql;

  vmbusData = HvpVmbusGetVmbusData(VmbusDeviceObject);
  if (vmbusData == NULL) {
    return STATUS_INVALID_DEVICE_REQUEST;
  }

  HvDbgPrint("Start channel ID: %u, matching type: %08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
    *ChannelId, ChannelType.Data1, ChannelType.Data2, ChannelType.Data3,
    ChannelType.Data4[0], ChannelType.Data4[1], ChannelType.Data4[2], ChannelType.Data4[3],
    ChannelType.Data4[4], ChannelType.Data4[5], ChannelType.Data4[6], ChannelType.Data4[7]
  );

  // Search for the next matching channel.
  *ChannelData = NULL;
  KeAcquireSpinLock(&vmbusData->ChannelMapLock, &irql);
  for (ULONG i = *ChannelId; i < ARRAYSIZE(vmbusData->ChannelMap); i++) {
    if ((vmbusData->ChannelMap[i] != NULL) &&
      (RtlCompareMemory(&vmbusData->ChannelMap[i]->ChannelType, &ChannelType, sizeof (ChannelType)) == sizeof (ChannelType))) {
      *ChannelData = vmbusData->ChannelMap[i];
      break;
    }
  }
  KeReleaseSpinLock(&vmbusData->ChannelMapLock, irql);

  if (*ChannelData == NULL) {
    return STATUS_NOT_FOUND;
  }
  HvDbgPrint("Found channel %u data 0x%X", (*ChannelData)->ChannelId, *ChannelData);

  *ChannelId = (*ChannelData)->ChannelId;
  return STATUS_SUCCESS;
}

HYPERV_API
NTSTATUS
HvVmbusAllocateBuffer(
  IN  ULONG     Length,
  OUT PVOID     *Buffer,
  OUT PMDL      *Mdl OPTIONAL
  )
{
  *Buffer = ExAllocatePool(NonPagedPool, Length);
  if (*Buffer == NULL) {
    return STATUS_INSUFFICIENT_RESOURCES;
  }

  if (Mdl != NULL) {
    *Mdl = IoAllocateMdl(*Buffer, Length, FALSE, FALSE, NULL);
    if (*Mdl == NULL) {
      ExFreePool(*Buffer);
      *Buffer = NULL;
      return STATUS_INSUFFICIENT_RESOURCES;
    }

    MmBuildMdlForNonPagedPool(*Mdl);
  }

  return STATUS_SUCCESS;
}

HYPERV_API
VOID
HvVmbusFreeBuffer(
  IN PVOID    Buffer,
  IN PMDL     Mdl OPTIONAL
  )
{
  if (Mdl != NULL) {
    IoFreeMdl(Mdl);
  }
  ExFreePool(Buffer);
}
