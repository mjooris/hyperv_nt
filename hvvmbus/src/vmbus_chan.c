//
// vmbus_chan.c
// Hyper-V VMBus driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvvmbus.h"

/// @brief DPC subfunction adding a new channel in response to channel offers.
///        This function runs at IRQL DISPATCH_LEVEL.
/// @param Dpc A pointer to the DPC object used to invoke this routine.
/// @param VmbusData A pointer to the VMBus driver context.
/// @param ChannelOfferMsg A pointer to the VMBus channel offer message.
VOID
HvpVmbusChannelOfferDpc(
  IN     PKDPC                        Dpc,
  IN OUT PHVVMBUS_DATA                VmbusData,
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
  HvKdPrint("  flags: 0x%X, dint: %u, cid: %u", ChannelOfferMsg->Flags, ChannelOfferMsg->DedicatedInterrupt, ChannelOfferMsg->ConnectionId);

  // Check if channel is already present. TODO does this need a lock?
  if (VmbusData->ChannelMap[ChannelOfferMsg->ChannelId] != NULL) {
    return;
  }

  // Allocate new channel data.
  vmbusChannelData = ExAllocatePool(NonPagedPool, sizeof (HVVMBUS_CHANNEL_DATA));
  if (vmbusChannelData == NULL) {
    return;
  }

  vmbusChannelData->VmbusData           = VmbusData;
  vmbusChannelData->ChannelId           = ChannelOfferMsg->ChannelId;
  vmbusChannelData->ChannelType         = ChannelOfferMsg->ChannelType;
  vmbusChannelData->InstanceId          = ChannelOfferMsg->InstanceId;
  vmbusChannelData->Flags               = ChannelOfferMsg->Flags;
  vmbusChannelData->HasDedicatedInterrupt = ChannelOfferMsg->DedicatedInterrupt != 0; // TODO: Handle Server 2008, doesn't use this.
  vmbusChannelData->ConnectionSignalId  = ChannelOfferMsg->ConnectionId; // TODO: Handle Server 2008, doesn't use this.
  vmbusChannelData->IsOpen              = FALSE;

  KeInitializeSpinLock(&vmbusChannelData->SpinLock);
  KeInitializeDpc(&vmbusChannelData->EventDpc, (PKDEFERRED_ROUTINE) HvpVmbusChannelEventDpc, vmbusChannelData);

  vmbusChannelData->EventCallback         = NULL;
  vmbusChannelData->EventCallbackContext1 = NULL;
  vmbusChannelData->EventCallbackContext2 = NULL;

  // Create ANSI device name.
  sprintf(ntNameBuffer, HV_VMBUS_CHANNEL_PATH, ChannelOfferMsg->ChannelId);
  RtlInitString(&ntNameString, ntNameBuffer);

  // Convert device name to Unicode.
  ntStatus = RtlAnsiStringToUnicodeString(&ntUnicodeString, &ntNameString, TRUE);
  if (!NT_SUCCESS(ntStatus)) {
    return;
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
    return;
  }
  vmbusChannelData->DeviceObject->DeviceExtension = vmbusChannelData;

  HvKdPrint("Created channel %u device object at %p", vmbusChannelData->ChannelId, vmbusChannelData->DeviceObject);

  // Add channel to channel data.
  KeAcquireSpinLockAtDpcLevel(&VmbusData->ChannelMapLock);
  VmbusData->ChannelMap[vmbusChannelData->ChannelId] = vmbusChannelData;
  KeReleaseSpinLockFromDpcLevel(&VmbusData->ChannelMapLock);
}

/// @brief DPC subfunction removing a current channel in response to rescinded channel offers.
///        This function runs at IRQL DISPATCH_LEVEL.
/// @param Dpc A pointer to the DPC object used to invoke this routine.
/// @param VmbusData A pointer to the VMBus driver context.
/// @param ChannelOfferMsg A pointer to the VMBus channel rescind offer message.
VOID
HvpVmbusRescindChannelOfferDpc(
  IN     PKDPC                                Dpc,
  IN OUT PHVVMBUS_DATA                        VmbusData,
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
    return;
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
}

/// @brief DPC function handling new channel events.
///        This function runs at IRQL DISPATCH_LEVEL.
/// @param Dpc A pointer to the DPC object used to invoke this routine.
/// @param VmbusChannelData A pointer to the VMBus channel driver context.
/// @param SystemArgument1 Not used.
/// @param SystemArgument2 Not used.
VOID
HvpVmbusChannelEventDpc(
  IN PKDPC Dpc,
  IN PHVVMBUS_CHANNEL_DATA VmbusChannelData,
  IN PVOID SystemArgument1,
  IN PVOID SystemArgument2
  )
{
  PHVCHANNEL_EVENT_CALLBACK Callback;
  PVOID                     Context1;
  PVOID                     Context2;

  // Get the callback data.
  KeAcquireSpinLockAtDpcLevel(&VmbusChannelData->SpinLock);
  Callback = VmbusChannelData->EventCallback;
  Context1 = VmbusChannelData->EventCallbackContext1;
  Context2 = VmbusChannelData->EventCallbackContext2;
  KeReleaseSpinLockFromDpcLevel(&VmbusChannelData->SpinLock);

  // Invoke callback for event, if any.
  if (Callback != NULL) {
    Callback(Context1, Context2);
  }
}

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
HvpVmbusCreateGpadl(
  IN OUT PHVVMBUS_CHANNEL_DATA VmbusChannelData,
  IN     ULONG Length,
     OUT PVOID *Buffer,
     OUT PULONG GpadlId
  )
{
  PHVVMBUS_DATA               vmbusData;
  PVMBUS_MESSAGE_CREATE_GPADL createGpadlMsg;
  ULONG                       createGpadlMsgSize;
  ULONG                       pfnRangeLength;
  ULONG                       pageCount;
  ULONG                       createGpadlMsgPageCount;
  PHYSICAL_ADDRESS            physAddress;
  ULARGE_INTEGER              physPageIndex;
  BOOLEAN                     multipleMessages;
  NTSTATUS                    ntStatus;

  vmbusData = VmbusChannelData->VmbusData;

  if ((Length == 0) || (Length != ROUND_TO_PAGES(Length))) {
    return STATUS_INVALID_PARAMETER;
  }

  // Max pages allowed in a single GPADL is 8192.
  pageCount = BYTES_TO_PAGES(Length);
  if (pageCount > VMBUS_GPADL_MAX_PAGES) {
    return STATUS_INVALID_PARAMETER;
  }

  // Allocate new contiguous buffer and a new GPADL ID.
  *Buffer = MmAllocateContiguousMemory(Length, gMaxDmaAddr);
  if (*Buffer == NULL) {
    return STATUS_INSUFFICIENT_RESOURCES;
  }
  *GpadlId = HvpVmbusGetNextGpadlId(vmbusData);

  // Determine if multiple messages are required.
  // For small requests, only a single creation message is needed.
  // For larger requests, a creation message + one or more additional messages are needed.
  multipleMessages = pageCount > VMBUS_MESSAGE_CREATE_GPADL_MAX_PFNS;
  HvKdPrint("Allocated GPADL ID 0x%X for channel %u, %u pages at va 0x%X, multi: %u",
    *GpadlId, VmbusChannelData->ChannelId, pageCount, *Buffer, multipleMessages);

  // Create the GPADL creation message.
  createGpadlMsgPageCount = multipleMessages ? VMBUS_MESSAGE_CREATE_GPADL_MAX_PFNS : pageCount;
  createGpadlMsgSize = sizeof (*createGpadlMsg) + (sizeof (ULARGE_INTEGER) * createGpadlMsgPageCount);
  createGpadlMsg = (PVMBUS_MESSAGE_CREATE_GPADL) ExAllocatePool(NonPagedPool, createGpadlMsgSize);
  if (createGpadlMsg == NULL) {
    MmFreeContiguousMemory(*Buffer);
    *Buffer = NULL;
    return STATUS_INSUFFICIENT_RESOURCES;
  }

  createGpadlMsg->Header.MessageType    = VmbusMessageTypeCreateGpadl;
  createGpadlMsg->ChannelId             = VmbusChannelData->ChannelId;
  createGpadlMsg->GpadlId               = *GpadlId;
  createGpadlMsg->RangeCount            = 1;
  createGpadlMsg->TotalRangeArrayLength = sizeof (createGpadlMsg->Range) + (pageCount * sizeof (ULARGE_INTEGER));
  createGpadlMsg->Range.ByteOffset      = 0;
  createGpadlMsg->Range.ByteCount       = Length;

  physAddress = MmGetPhysicalAddress(*Buffer);
  physPageIndex.QuadPart = physAddress.LowPart >> PAGE_SHIFT; //(ULONGLONG) (LiShr(physAddress, PAGE_SHIFT)).QuadPart;// (ULONGLONG)(physAddress.QuadPart >> PAGE_SHIFT);
  for (ULONG i = 0; i < createGpadlMsgPageCount; i++) {
    createGpadlMsg->Range.Pfns[i] = physPageIndex;
    physPageIndex.QuadPart++;
  }

  // Send the creation message.
  ntStatus = HvpVmbusSendMessageWithSize(vmbusData, (PVMBUS_MESSAGE) createGpadlMsg, createGpadlMsgSize);
  if (!NT_SUCCESS(ntStatus)) {
    ExFreePool(createGpadlMsg);
    MmFreeContiguousMemory(*Buffer);
    *Buffer = NULL;
    return ntStatus;
  }

  ExFreePool(createGpadlMsg);

  if (multipleMessages) {
    // TODO.
  }

  ntStatus = KeWaitForSingleObject(
    &vmbusData->CreateGpadlResponseEvent,
    Executive,
    KernelMode,
    FALSE,
    &vmbusData->CreateGpadlResponseTimeout
  );
  if (ntStatus == STATUS_TIMEOUT) {
    HvKdPrint("Timed out waiting for VMBus GPADL creation response");
    return ntStatus;
  }

  HvKdPrint("Channel %u GPADL creation result: 0x%X", vmbusData->CreateGpadlResponse.ChannelId,
    vmbusData->CreateGpadlResponse.Result);

  ntStatus = STATUS_SUCCESS;
  if (vmbusData->CreateGpadlResponse.Result != HV_RESULT_OK) {
    return STATUS_IO_DEVICE_ERROR;
  }

  RtlZeroMemory(*Buffer, Length);
  return STATUS_SUCCESS;
}

VOID
HvpVmbusChannelSignal(
  IN PHVVMBUS_CHANNEL_DATA VmbusChannelData
  )
{
  HYPERCALLSTATUS hypercallStatus;

  if (!VmbusChannelData->HasDedicatedInterrupt) {
    InterlockedBitTestAndSet(VmbusChannelData->VmbusData->VmbusTxEventFlags->Flags32, VmbusChannelData->ChannelId);
  }

  hypercallStatus = HvpHypercallSignalEvent(VmbusChannelData->VmbusData, VmbusChannelData->ConnectionSignalId);
  if (hypercallStatus != HYPERCALL_STATUS_SUCCESS) {
    HvKdPrint("Failed to signal channel %u (connection ID %u) with status 0x%X", VmbusChannelData->ChannelId, VmbusChannelData->ConnectionSignalId, hypercallStatus);
  }
}

ULONG
HvpVmbusChannelReadRxRing(
  IN  PHVVMBUS_CHANNEL_DATA VmbusChannelData,
  IN  ULONG                 ReadIndex,
  IN  ULONG                 ReadLength,
  OUT PVOID                 Buffer,
  IN  ULONG                 Length
  )
{
  ULONG fragmentLength;

  // Copy data from the ring, accounting for wraparound if needed.
  if (Length > (VmbusChannelData->RxRingLength - ReadIndex)) {
    fragmentLength = VmbusChannelData->RxRingLength - ReadIndex;
    HvKdPrint("RX wraparound by %u bytes", fragmentLength);

    RtlCopyMemory(Buffer, &VmbusChannelData->RxRing->Buffer[ReadIndex], fragmentLength);
    RtlCopyMemory(((PUCHAR) Buffer) + fragmentLength, VmbusChannelData->RxRing->Buffer, Length - fragmentLength);
  } else {
    RtlCopyMemory(Buffer, &VmbusChannelData->RxRing->Buffer[ReadIndex], Length);
  }

  return HvpVmbusChannelSeekRxRing(VmbusChannelData, ReadIndex, ReadLength);
}

ULONG
HvpVmbusChannelWriteTxRing(
  IN  PHVVMBUS_CHANNEL_DATA VmbusChannelData,
  IN  ULONG                 WriteIndex,
  IN  PVOID                 Buffer,
  IN  ULONG                 Length
  )
{
  ULONG fragmentLength;

  // Copy data to the ring, accounting for wraparound if needed.
  if (Length > (VmbusChannelData->TxRingLength - WriteIndex)) {
    fragmentLength = VmbusChannelData->TxRingLength - WriteIndex;
    HvKdPrint("TX wraparound by %u bytes", fragmentLength);

    RtlCopyMemory(&VmbusChannelData->TxRing->Buffer[WriteIndex], Buffer, fragmentLength);
    RtlCopyMemory(VmbusChannelData->TxRing->Buffer, ((PUCHAR) Buffer) + fragmentLength, Length - fragmentLength);
  } else {
    RtlCopyMemory(&VmbusChannelData->TxRing->Buffer[WriteIndex], Buffer, Length);
  }

  // Advance the write index, making sure to account for wraparound.
  return (WriteIndex + Length) % VmbusChannelData->TxRingLength;
}

ULONG
HvpVmbusChannelZeroTxRing(
  IN  PHVVMBUS_CHANNEL_DATA VmbusChannelData,
  IN  ULONG                 WriteIndex,
  IN  ULONG                 Length
  )
{
  ULONG fragmentLength;

  // Zero the ring buffer, accounting for wraparound if needed.
  if (Length > (VmbusChannelData->TxRingLength - WriteIndex)) {
    fragmentLength = VmbusChannelData->TxRingLength - WriteIndex;
    HvKdPrint("TX wraparound by %u bytes", fragmentLength);

    RtlZeroMemory(&VmbusChannelData->TxRing->Buffer[WriteIndex], fragmentLength);
    RtlZeroMemory(VmbusChannelData->TxRing->Buffer, Length - fragmentLength);
  } else {
    RtlZeroMemory(&VmbusChannelData->TxRing->Buffer[WriteIndex], Length);
  }

  // Advance the write index, making sure to account for wraparound.
  return (WriteIndex + Length) % VmbusChannelData->TxRingLength;
}
