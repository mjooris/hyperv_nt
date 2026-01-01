//
// vmbus_chan.c
// Hyper-V VMBus driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvvmbus.h"

NTSTATUS
HvpVmbusRequestChannels(
  IN PHVVMBUS_DATA VmbusData
  )
{
  VMBUS_MESSAGE_REQUEST_CHANNELS  requestChannelsMsg;
  NTSTATUS                        ntStatus;

  requestChannelsMsg.Header.MessageType = VmbusMessageTypeRequestChannels;

  // Send request channels message to VMBus.
  ntStatus = HvpVmbusSendMessage(VmbusData, (PVMBUS_MESSAGE) &requestChannelsMsg);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  // Wait for request channels response to be received.
  ntStatus = KeWaitForSingleObject(
    &VmbusData->RequestChannelsEvent,
    Executive,
    KernelMode,
    FALSE,
    &VmbusData->RequestChannelsTimeout
  );
  if (ntStatus == STATUS_TIMEOUT) {
    HvKdPrint("Timed out waiting for VMBus request channels response");
    return ntStatus;
  }

  return STATUS_SUCCESS;
}

NTSTATUS
HvpDpcVmbusHandleChannelOffer(
  IN     PKDPC Dpc,
  IN OUT PHVVMBUS_DATA VmbusData,
  IN     PVMBUS_MESSAGE_CHANNEL_OFFER ChannelOfferMsg
  )
{
  PHVVMBUS_CHANNEL_DATA vmbusChannelData;
  UCHAR                 ntNameBuffer[64];
  ANSI_STRING           ntNameString;
  UNICODE_STRING        ntUnicodeString;
  NTSTATUS              ntStatus;

  HvKdPrint("New VMBus channel %u type: %08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
    ChannelOfferMsg->ChannelId, ChannelOfferMsg->ChannelType.Data1, ChannelOfferMsg->ChannelType.Data2, ChannelOfferMsg->ChannelType.Data3,
    ChannelOfferMsg->ChannelType.Data4[0], ChannelOfferMsg->ChannelType.Data4[1], ChannelOfferMsg->ChannelType.Data4[2], ChannelOfferMsg->ChannelType.Data4[3],
    ChannelOfferMsg->ChannelType.Data4[4], ChannelOfferMsg->ChannelType.Data4[5], ChannelOfferMsg->ChannelType.Data4[6], ChannelOfferMsg->ChannelType.Data4[7]
  );
  HvKdPrint("  instance ID: %08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
    ChannelOfferMsg->ChannelId, ChannelOfferMsg->InstanceId.Data1, ChannelOfferMsg->InstanceId.Data2, ChannelOfferMsg->InstanceId.Data3,
    ChannelOfferMsg->InstanceId.Data4[0], ChannelOfferMsg->InstanceId.Data4[1], ChannelOfferMsg->InstanceId.Data4[2], ChannelOfferMsg->InstanceId.Data4[3],
    ChannelOfferMsg->InstanceId.Data4[4], ChannelOfferMsg->InstanceId.Data4[5], ChannelOfferMsg->InstanceId.Data4[6], ChannelOfferMsg->InstanceId.Data4[7]
  );
  HvKdPrint("  flags: 0x%X", ChannelOfferMsg->Flags);

  // Check if channel is already present. TODO does this need a lock?
  if (VmbusData->ChannelMap[ChannelOfferMsg->ChannelId] != NULL) {
    return STATUS_DEVICE_ALREADY_ATTACHED;
  }

  // Allocate new channel data.
  vmbusChannelData = ExAllocatePool(NonPagedPool, sizeof (HVVMBUS_CHANNEL_DATA));
  if (vmbusChannelData == NULL) {
    return STATUS_INSUFFICIENT_RESOURCES;
  }

  vmbusChannelData->VmbusData   = VmbusData;
  vmbusChannelData->ChannelId   = ChannelOfferMsg->ChannelId;
  vmbusChannelData->ChannelType = ChannelOfferMsg->ChannelType;
  vmbusChannelData->InstanceId  = ChannelOfferMsg->InstanceId;
  vmbusChannelData->Flags       = ChannelOfferMsg->Flags;
  vmbusChannelData->IsOpen      = FALSE;

  // Create ANSI device name.
  sprintf(ntNameBuffer, HV_VMBUS_CHANNEL_PATH, ChannelOfferMsg->ChannelId);
  RtlInitString(&ntNameString, ntNameBuffer);

  // Convert device name to Unicode.
  ntStatus = RtlAnsiStringToUnicodeString(&ntUnicodeString, &ntNameString, TRUE);
  if (!NT_SUCCESS(ntStatus)) {
    return STATUS_INSUFFICIENT_RESOURCES;
  }

  // Create new device object.
  ntStatus = IoCreateDevice(
    VmbusData->DriverObject,
    sizeof (HVVMBUS_CHANNEL_DATA),
    &ntUnicodeString,
    FILE_DEVICE_HVCHANNEL,
    0,
    FALSE,
    &vmbusChannelData->DeviceObject
  );
  if (!NT_SUCCESS(ntStatus)) {
    ExFreePool(vmbusChannelData);
    return ntStatus;
  }
  vmbusChannelData->DeviceObject->DeviceExtension = vmbusChannelData;

  HvKdPrint("Created channel %u device object at %p", vmbusChannelData->ChannelId, vmbusChannelData->DeviceObject);

  // Add channel to channel data.
  KeAcquireSpinLockAtDpcLevel(&VmbusData->ChannelMapLock);
  VmbusData->ChannelMap[vmbusChannelData->ChannelId] = vmbusChannelData;
  KeReleaseSpinLockFromDpcLevel(&VmbusData->ChannelMapLock);

  return STATUS_SUCCESS;
}

NTSTATUS
HvpDpcVmbusHandleRescindChannelOffer(
  IN     PKDPC Dpc,
  IN OUT PHVVMBUS_DATA VmbusData,
  IN     PVMBUS_MESSAGE_RESCIND_CHANNEL_OFFER RescindChannelOfferMsg
  )
{
  PHVVMBUS_CHANNEL_DATA       vmbusChannelData;
  VMBUS_MESSAGE_FREE_CHANNEL  freeChannelMsg;
  NTSTATUS                    ntStatus;

  HvKdPrint("Removed VMBus channel %u", RescindChannelOfferMsg->ChannelId);

  KeAcquireSpinLockAtDpcLevel(&VmbusData->ChannelMapLock);
  if (VmbusData->ChannelMap[RescindChannelOfferMsg->ChannelId] == NULL) {
    KeReleaseSpinLockFromDpcLevel(&VmbusData->ChannelMapLock);
    return STATUS_DEVICE_DOES_NOT_EXIST;
  }

  // Remove channel from current channels.
  vmbusChannelData = VmbusData->ChannelMap[RescindChannelOfferMsg->ChannelId];
  VmbusData->ChannelMap[RescindChannelOfferMsg->ChannelId] = NULL;
  KeReleaseSpinLockFromDpcLevel(&VmbusData->ChannelMapLock);

  ExFreePool(vmbusChannelData); // TODO: There is definitely more than this. Need to determine if such hot removes are even possible for some drivers.

  // Notify Hyper-V the channel ID can be freed.
  freeChannelMsg.Header.MessageType = VmbusMessageTypeFreeChannel;
  freeChannelMsg.ChannelId          = RescindChannelOfferMsg->ChannelId;
  ntStatus = HvpVmbusSendMessage(VmbusData, (PVMBUS_MESSAGE) &freeChannelMsg);
  if (!NT_SUCCESS(ntStatus)) {
    
  }

  return STATUS_SUCCESS;
}
