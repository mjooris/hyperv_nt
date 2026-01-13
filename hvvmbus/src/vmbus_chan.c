//
// vmbus_chan.c
// Hyper-V VMBus driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvvmbus.h"

VOID
HvpVmbusChannelOfferDpc(
  IN     PKDPC                        Dpc,
  IN OUT PHVVMBUS_DATA                VmbusData,
  IN     PVMBUS_MESSAGE_CHANNEL_OFFER ChannelOfferMsg
  )
{
  PHVCHANNEL_DATA channelData;
  NTSTATUS        ntStatus;

  HvDbgPrint("New VMBus channel %u type: %08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
    ChannelOfferMsg->ChannelId, ChannelOfferMsg->ChannelType.Data1, ChannelOfferMsg->ChannelType.Data2, ChannelOfferMsg->ChannelType.Data3,
    ChannelOfferMsg->ChannelType.Data4[0], ChannelOfferMsg->ChannelType.Data4[1], ChannelOfferMsg->ChannelType.Data4[2], ChannelOfferMsg->ChannelType.Data4[3],
    ChannelOfferMsg->ChannelType.Data4[4], ChannelOfferMsg->ChannelType.Data4[5], ChannelOfferMsg->ChannelType.Data4[6], ChannelOfferMsg->ChannelType.Data4[7]
  );
  HvDbgPrint("  instance ID: %08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
    ChannelOfferMsg->ChannelId, ChannelOfferMsg->InstanceId.Data1, ChannelOfferMsg->InstanceId.Data2, ChannelOfferMsg->InstanceId.Data3,
    ChannelOfferMsg->InstanceId.Data4[0], ChannelOfferMsg->InstanceId.Data4[1], ChannelOfferMsg->InstanceId.Data4[2], ChannelOfferMsg->InstanceId.Data4[3],
    ChannelOfferMsg->InstanceId.Data4[4], ChannelOfferMsg->InstanceId.Data4[5], ChannelOfferMsg->InstanceId.Data4[6], ChannelOfferMsg->InstanceId.Data4[7]
  );
  HvDbgPrint("  flags: 0x%X, dint: %u, cid: %u", ChannelOfferMsg->Flags, ChannelOfferMsg->DedicatedInterrupt, ChannelOfferMsg->ConnectionId);

  // Check if channel is already present. TODO does this need a lock?
  if (VmbusData->ChannelMap[ChannelOfferMsg->ChannelId] != NULL) {
    return;
  }

  // Allocate new channel data.
  channelData = ExAllocatePool(NonPagedPool, sizeof (*channelData));
  if (channelData == NULL) {
    return;
  }

  channelData->VmbusData              = VmbusData;
  channelData->DebugPrint             = FALSE;
  channelData->DebugVerbosePrint      = FALSE;
  channelData->ChannelId              = ChannelOfferMsg->ChannelId;
  channelData->ChannelType            = ChannelOfferMsg->ChannelType;
  channelData->InstanceId             = ChannelOfferMsg->InstanceId;
  channelData->Flags                  = ChannelOfferMsg->Flags;
  channelData->HasDedicatedInterrupt  = ChannelOfferMsg->DedicatedInterrupt != 0; // TODO: Handle Server 2008, doesn't use this.
  channelData->ConnectionSignalId     = ChannelOfferMsg->ConnectionId; // TODO: Handle Server 2008, doesn't use this.
  channelData->IsOpen                 = FALSE;
  channelData->Callback               = NULL;
  channelData->CallbackContext        = NULL;

  KeInitializeSpinLock(&channelData->SpinLock);
  KeInitializeDpc(&channelData->EventDpc, (PKDEFERRED_ROUTINE) HvpVmbusChannelEventDpc, channelData);

  // Add channel to channel data.
  KeAcquireSpinLockAtDpcLevel(&VmbusData->ChannelMapLock);
  VmbusData->ChannelMap[channelData->ChannelId] = channelData;
  KeReleaseSpinLockFromDpcLevel(&VmbusData->ChannelMapLock);

  HvDbgPrint("Added channel %u data at %p", channelData->ChannelId, channelData);
}

VOID
HvpVmbusRescindChannelOfferDpc(
  IN     PKDPC                                Dpc,
  IN OUT PHVVMBUS_DATA                        VmbusData,
  IN     PVMBUS_MESSAGE_RESCIND_CHANNEL_OFFER RescindChannelOfferMsg
  )
{
  PHVCHANNEL_DATA             channelData;
  VMBUS_MESSAGE_FREE_CHANNEL  freeChannelMsg;
  NTSTATUS                    ntStatus;

  HvDbgPrint("Removed VMBus channel %u", RescindChannelOfferMsg->ChannelId);

  KeAcquireSpinLockAtDpcLevel(&VmbusData->ChannelMapLock);
  if (VmbusData->ChannelMap[RescindChannelOfferMsg->ChannelId] == NULL) {
    KeReleaseSpinLockFromDpcLevel(&VmbusData->ChannelMapLock);
    return;
  }

  // Remove channel from current channels.
  channelData = VmbusData->ChannelMap[RescindChannelOfferMsg->ChannelId];
  VmbusData->ChannelMap[RescindChannelOfferMsg->ChannelId] = NULL;
  KeReleaseSpinLockFromDpcLevel(&VmbusData->ChannelMapLock);

  ExFreePool(channelData); // TODO: There is definitely more than this. Need to determine if such hot removes are even possible for some drivers.

  // Notify Hyper-V the channel ID can be freed.
  freeChannelMsg.Header.MessageType = VmbusMessageTypeFreeChannel;
  freeChannelMsg.ChannelId          = RescindChannelOfferMsg->ChannelId;
  ntStatus = HvpVmbusSendMessage(VmbusData, (PVMBUS_MESSAGE) &freeChannelMsg);
  if (!NT_SUCCESS(ntStatus)) {
    
  }
}

VOID
HvpVmbusChannelEventDpc(
  IN PKDPC            Dpc,
  IN PHVCHANNEL_DATA  ChannelData,
  IN PVOID            SystemArgument1,
  IN PVOID            SystemArgument2
  )
{
  PHVCHANNEL_CALLBACK   Callback;
  PVOID                 Context;

  // Get the callback data.
  KeAcquireSpinLockAtDpcLevel(&ChannelData->SpinLock);
  Callback = ChannelData->Callback;
  Context  = ChannelData->CallbackContext;
  KeReleaseSpinLockFromDpcLevel(&ChannelData->SpinLock);

  // Invoke callback for event, if any.
  if (Callback != NULL) {
    Callback(ChannelData, Context);
  }
}

NTSTATUS
HvpVmbusRequestChannels(
  IN PHVVMBUS_DATA  VmbusData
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
    HvDbgPrint("Timed out waiting for VMBus request channels response");
    return ntStatus;
  }

  return STATUS_SUCCESS;
}

NTSTATUS
HvpVmbusCreateGpadl(
  IN OUT PHVCHANNEL_DATA  ChannelData,
  IN     ULONG            Length,
     OUT PVOID            *Buffer,
     OUT PULONG           GpadlId
  )
{
  PVOID                             msgBuffer;
  PVMBUS_MESSAGE_CREATE_GPADL       createGpadlMsg;
  PVMBUS_MESSAGE_CREATE_GPADL_PAGES createGpadlPagesMsg;

  PHVVMBUS_DATA               vmbusData;
  ULONG                       msgSize;
  ULONG                       pfnRangeLength;
  ULONG                       pagesRemaining;
  ULONG                       pageCount;
  ULONG                       pageMsgCount;
  PHYSICAL_ADDRESS            physAddress;
  ULARGE_INTEGER              physPageIndex;
  BOOLEAN                     multipleMessages;
  NTSTATUS                    ntStatus;

  vmbusData = ChannelData->VmbusData;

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

  // Allocate temporary buffer for messages.
  msgBuffer = ExAllocatePool(NonPagedPool, HYPERCALL_MAX_DATA_SIZE);
  if (msgBuffer == NULL) {
    MmFreeContiguousMemory(*Buffer);
    *Buffer = NULL;
    return STATUS_INSUFFICIENT_RESOURCES;
  }

  // Determine if multiple messages are required.
  // For small requests, only a single creation message is needed.
  // For larger requests, a creation message + one or more additional messages are needed.
  multipleMessages = pageCount > VMBUS_MESSAGE_CREATE_GPADL_MAX_PFNS;
  HvChanDbgPrint(ChannelData, "Allocated GPADL ID 0x%X %u pages at va 0x%X, multi: %u",
    *GpadlId, pageCount, *Buffer, multipleMessages);

  // Create the GPADL creation message.
  pageMsgCount = multipleMessages ? VMBUS_MESSAGE_CREATE_GPADL_MAX_PFNS : pageCount;
  msgSize = sizeof (*createGpadlMsg) + (sizeof (ULARGE_INTEGER) * pageMsgCount);

  createGpadlMsg = (PVMBUS_MESSAGE_CREATE_GPADL) msgBuffer;
  createGpadlMsg->Header.MessageType    = VmbusMessageTypeCreateGpadl;
  createGpadlMsg->ChannelId             = ChannelData->ChannelId;
  createGpadlMsg->GpadlId               = *GpadlId;
  createGpadlMsg->RangeCount            = 1;
  createGpadlMsg->TotalRangeArrayLength = sizeof (createGpadlMsg->Range) + (pageCount * sizeof (ULARGE_INTEGER));
  createGpadlMsg->Range.ByteOffset      = 0;
  createGpadlMsg->Range.ByteCount       = Length;

  physAddress = MmGetPhysicalAddress(*Buffer);
  physPageIndex.QuadPart = physAddress.LowPart >> PAGE_SHIFT; //(ULONGLONG) (LiShr(physAddress, PAGE_SHIFT)).QuadPart;// (ULONGLONG)(physAddress.QuadPart >> PAGE_SHIFT);
  for (ULONG i = 0; i < pageMsgCount; i++) {
    createGpadlMsg->Range.Pfns[i] = physPageIndex;
    physPageIndex.QuadPart++;
  }

  // Send the creation message.
  ntStatus = HvpVmbusSendMessageWithSize(vmbusData, (PVMBUS_MESSAGE) createGpadlMsg, msgSize);
  if (!NT_SUCCESS(ntStatus)) {
    ExFreePool(msgBuffer);
    MmFreeContiguousMemory(*Buffer);
    *Buffer = NULL;
    return ntStatus;
  }

  // If required, send the remainder GPADL body messages.
  if (multipleMessages) {
    pagesRemaining = pageCount - pageMsgCount;
    while (pagesRemaining > 0) {
      if (pagesRemaining > VMBUS_MESSAGE_CREATE_GPADL_PAGES_MAX_PFNS) {
        pageMsgCount = VMBUS_MESSAGE_CREATE_GPADL_PAGES_MAX_PFNS;
      } else {
        pageMsgCount = pagesRemaining;
      }

      // Create the next GPADL pages message.
      msgSize = sizeof (*createGpadlPagesMsg) + (sizeof (ULARGE_INTEGER) * pageMsgCount);
      createGpadlPagesMsg = (PVMBUS_MESSAGE_CREATE_GPADL_PAGES) msgBuffer;
      createGpadlPagesMsg->Header.MessageType   = VmbusMessageTypeCreateGpadlPages;
      createGpadlPagesMsg->GpadlId              = *GpadlId;

      for (ULONG i = 0; i < pageMsgCount; i++) {
        createGpadlPagesMsg->Pfns[i] = physPageIndex;
        physPageIndex.QuadPart++;
      }

      // Send the next message.
      ntStatus = HvpVmbusSendMessageWithSize(vmbusData, (PVMBUS_MESSAGE) createGpadlPagesMsg, msgSize);
      if (!NT_SUCCESS(ntStatus)) {
        ExFreePool(msgBuffer);
        MmFreeContiguousMemory(*Buffer);
        *Buffer = NULL;
        return ntStatus;
      }

      pagesRemaining -= pageMsgCount;
      HvChanDbgPrint(ChannelData, "Sent %u pages for GPADL ID 0x%X, %u remaining", pageMsgCount, *GpadlId, pagesRemaining);
    }
  }

  ExFreePool(msgBuffer);

  // Wait for the creation response to be received.
  ntStatus = KeWaitForSingleObject(
    &vmbusData->CreateGpadlResponseEvent,
    Executive,
    KernelMode,
    FALSE,
    &vmbusData->CreateGpadlResponseTimeout
  );
  if (ntStatus == STATUS_TIMEOUT) {
    HvDbgPrint("Timed out waiting for VMBus GPADL creation response");
    return ntStatus;
  }

  HvChanDbgPrint(ChannelData, "GPADL creation result: 0x%X", vmbusData->CreateGpadlResponse.Result);
  if (vmbusData->CreateGpadlResponse.Result != HV_RESULT_OK) {
    return STATUS_IO_DEVICE_ERROR;
  }

  RtlZeroMemory(*Buffer, Length);
  return STATUS_SUCCESS;
}

VOID
HvpVmbusChannelSignal(
  IN PHVCHANNEL_DATA  ChannelData
  )
{
  HYPERCALLSTATUS hypercallStatus;

  if (!ChannelData->HasDedicatedInterrupt) {
    InterlockedBitTestAndSet(ChannelData->VmbusData->VmbusTxEventFlags->Flags32, ChannelData->ChannelId);
  }

  hypercallStatus = HvpHypercallSignalEvent(ChannelData->VmbusData, ChannelData->ConnectionSignalId);
  if (hypercallStatus != HYPERCALL_STATUS_SUCCESS) {
    HvChanDbgPrint(ChannelData, "Failed to signal connection ID %u with status 0x%X", ChannelData->ConnectionSignalId, hypercallStatus);
  }
}

ULONG
HvpVmbusChannelReadRxRing(
  IN  PHVCHANNEL_DATA ChannelData,
  IN  ULONG           ReadIndex,
  IN  ULONG           ReadLength,
  OUT PVOID           Buffer,
  IN  ULONG           Length
  )
{
  ULONG fragmentLength;

  // Copy data from the ring, accounting for wraparound if needed.
  if (Length > (ChannelData->RxRingLength - ReadIndex)) {
    fragmentLength = ChannelData->RxRingLength - ReadIndex;
    HvChanDbgPrint(ChannelData, "RX wraparound by %u bytes", fragmentLength);

    RtlCopyMemory(Buffer, &ChannelData->RxRing->Buffer[ReadIndex], fragmentLength);
    RtlCopyMemory(((PUCHAR) Buffer) + fragmentLength, ChannelData->RxRing->Buffer, Length - fragmentLength);
  } else {
    RtlCopyMemory(Buffer, &ChannelData->RxRing->Buffer[ReadIndex], Length);
  }

  return HvpVmbusChannelSeekRxRing(ChannelData, ReadIndex, ReadLength);
}

ULONG
HvpVmbusChannelWriteTxRing(
  IN PHVCHANNEL_DATA  ChannelData,
  IN ULONG            WriteIndex,
  IN PVOID            Buffer,
  IN ULONG            Length
  )
{
  ULONG fragmentLength;

  // Copy data to the ring, accounting for wraparound if needed.
  if (Length > (ChannelData->TxRingLength - WriteIndex)) {
    fragmentLength = ChannelData->TxRingLength - WriteIndex;
    HvChanDbgPrint(ChannelData, "TX wraparound by %u bytes", fragmentLength);

    RtlCopyMemory(&ChannelData->TxRing->Buffer[WriteIndex], Buffer, fragmentLength);
    RtlCopyMemory(ChannelData->TxRing->Buffer, ((PUCHAR) Buffer) + fragmentLength, Length - fragmentLength);
  } else {
    RtlCopyMemory(&ChannelData->TxRing->Buffer[WriteIndex], Buffer, Length);
  }

  // Advance the write index, making sure to account for wraparound.
  return (WriteIndex + Length) % ChannelData->TxRingLength;
}

ULONG
HvpVmbusChannelZeroTxRing(
  IN PHVCHANNEL_DATA  ChannelData,
  IN ULONG            WriteIndex,
  IN ULONG            Length
  )
{
  ULONG fragmentLength;

  // Zero the ring buffer, accounting for wraparound if needed.
  if (Length > (ChannelData->TxRingLength - WriteIndex)) {
    fragmentLength = ChannelData->TxRingLength - WriteIndex;
    HvChanDbgPrint(ChannelData, "TX wraparound by %u bytes", fragmentLength);

    RtlZeroMemory(&ChannelData->TxRing->Buffer[WriteIndex], fragmentLength);
    RtlZeroMemory(ChannelData->TxRing->Buffer, Length - fragmentLength);
  } else {
    RtlZeroMemory(&ChannelData->TxRing->Buffer[WriteIndex], Length);
  }

  // Advance the write index, making sure to account for wraparound.
  return (WriteIndex + Length) % ChannelData->TxRingLength;
}
