//
// vmbus_chan_priv.c
// Hyper-V VMBus driver for Windows NT
//
// VMBus channel private functions
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvvmbus.h"

VOID
HpvVmbusChannelStartRxIsr(
  IN PHVCHANNEL_DATA  ChannelData
  )
{
  //
  // Enable RX interrupts and invoke DPC if data available.
  //
  ChannelData->RxRing->InterruptMask = 0;
  if (HviVmbusChannelGetRxAvailable(ChannelData) > 0) {
    KeInsertQueueDpc(&ChannelData->EventDpc, NULL, NULL);
  }
}

VOID
HvpVmbusChannelOfferDpc(
  IN     PKDPC                        Dpc,
  IN OUT PHVVMBUS_DATA                VmbusData,
  IN     PVMBUS_MESSAGE_CHANNEL_OFFER ChannelOfferMsg
  )
{
  PHVCHANNEL_DATA channelData;

  HvDbgPrint("New VMBus channel %u type: %08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
    ChannelOfferMsg->ChannelId, ChannelOfferMsg->ChannelType.Data1, ChannelOfferMsg->ChannelType.Data2, ChannelOfferMsg->ChannelType.Data3,
    ChannelOfferMsg->ChannelType.Data4[0], ChannelOfferMsg->ChannelType.Data4[1], ChannelOfferMsg->ChannelType.Data4[2], ChannelOfferMsg->ChannelType.Data4[3],
    ChannelOfferMsg->ChannelType.Data4[4], ChannelOfferMsg->ChannelType.Data4[5], ChannelOfferMsg->ChannelType.Data4[6], ChannelOfferMsg->ChannelType.Data4[7]
  );
  HvDbgPrint("  instance ID: %08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
    ChannelOfferMsg->InstanceId.Data1, ChannelOfferMsg->InstanceId.Data2, ChannelOfferMsg->InstanceId.Data3,
    ChannelOfferMsg->InstanceId.Data4[0], ChannelOfferMsg->InstanceId.Data4[1], ChannelOfferMsg->InstanceId.Data4[2], ChannelOfferMsg->InstanceId.Data4[3],
    ChannelOfferMsg->InstanceId.Data4[4], ChannelOfferMsg->InstanceId.Data4[5], ChannelOfferMsg->InstanceId.Data4[6], ChannelOfferMsg->InstanceId.Data4[7]
  );
  HvDbgPrint("  flags: 0x%X, dedicated int: %u, conn ID: %u", ChannelOfferMsg->Flags, ChannelOfferMsg->DedicatedInterrupt, ChannelOfferMsg->ConnectionId);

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
  channelData->DebugLevel             = 0;
  channelData->ChannelId              = ChannelOfferMsg->ChannelId;
  channelData->ChannelType            = ChannelOfferMsg->ChannelType;
  channelData->InstanceId             = ChannelOfferMsg->InstanceId;
  channelData->Flags                  = ChannelOfferMsg->Flags;
  channelData->IsOpen                 = FALSE;
  channelData->Callback               = NULL;
  channelData->CallbackContext        = NULL;

  if (VmbusData->VmbusVersion > VMBUS_VERSION_WS2008) {
    channelData->HasDedicatedInterrupt  = ChannelOfferMsg->DedicatedInterrupt != 0;
    channelData->ConnectionSignalId     = ChannelOfferMsg->ConnectionId;
  } else {
    channelData->HasDedicatedInterrupt  = FALSE;
    channelData->ConnectionSignalId     = 2;
  }

  InitializeListHead(&channelData->GpadlList);

  KeInitializeSpinLock(&channelData->SpinLock);
  KeInitializeDpc(&channelData->EventDpc, (PKDEFERRED_ROUTINE) HvpVmbusChannelEventDpc, channelData);

  KeInitializeTimer(&channelData->DebugStatsTimer);
  KeInitializeDpc(&channelData->DebugStatsDpc, (PKDEFERRED_ROUTINE) HvpVmbusChannelStatsDpc, channelData);

  HvInitializeEvent(&channelData->CreateGpadlResponseEvent);
  HvInitializeEvent(&channelData->OpenResponseEvent);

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

  //
  // Get the callback data and invoke the callback.
  //
  Callback = ChannelData->Callback;
  Context  = ChannelData->CallbackContext;
  if (Callback != NULL) {
    Callback(ChannelData, Context);
  }
}

VOID
HvpVmbusChannelStatsDpc(
  IN PKDPC            Dpc,
  IN PHVCHANNEL_DATA  ChannelData,
  IN PVOID            SystemArgument1,
  IN PVOID            SystemArgument2
  )
{
  LARGE_INTEGER   statsTime;

  HvChanDbgPrint(ChannelData, 0, "TXR: 0x%X TXW: 0x%X TXI: 0x%X RXR: 0x%X RXW: 0x%X RXI: 0x%X",
    ChannelData->TxRing->ReadIndex, ChannelData->TxRing->WriteIndex, ChannelData->TxRing->InterruptMask,
    ChannelData->RxRing->ReadIndex, ChannelData->RxRing->WriteIndex, ChannelData->RxRing->InterruptMask
  );

  if (ChannelData->DebugStatsEnable) {
    statsTime.QuadPart = -(100000000);
    KeSetTimer(&ChannelData->DebugStatsTimer, statsTime, &ChannelData->DebugStatsDpc);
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
  HvResetEvent(&VmbusData->RequestChannelsEvent);
  ntStatus = HvpVmbusSendMessage(VmbusData, (PVMBUS_MESSAGE) &requestChannelsMsg);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  // Wait for request channels response to be received.
  if (!HvWaitEvent(&VmbusData->RequestChannelsEvent, VMBUS_TIMEOUT)) {
    HvDbgPrint("Timed out waiting for VMBus request channels response");
    return STATUS_TIMEOUT;
  }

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
    HvChanDbgPrint(ChannelData, 0, "Failed to signal connection ID %u with status 0x%X", ChannelData->ConnectionSignalId, hypercallStatus);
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
    HvChanDbgPrint(ChannelData, HVCHANNEL_DEBUG_MSG_WRAP, "RX wraparound by %u bytes", fragmentLength);

    RtlCopyMemory(Buffer, &ChannelData->RxRing->Buffer[ReadIndex], fragmentLength);
    RtlCopyMemory(((PUCHAR) Buffer) + fragmentLength, ChannelData->RxRing->Buffer, Length - fragmentLength);
  } else {
    RtlCopyMemory(Buffer, &ChannelData->RxRing->Buffer[ReadIndex], Length);
  }

  return HviVmbusChannelSeekRxRing(ChannelData, ReadIndex, ReadLength);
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
    HvChanDbgPrint(ChannelData, HVCHANNEL_DEBUG_MSG_WRAP, "TX wraparound by %u bytes", fragmentLength);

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
    HvChanDbgPrint(ChannelData, HVCHANNEL_DEBUG_MSG_WRAP, "TX wraparound by %u bytes", fragmentLength);

    RtlZeroMemory(&ChannelData->TxRing->Buffer[WriteIndex], fragmentLength);
    RtlZeroMemory(ChannelData->TxRing->Buffer, Length - fragmentLength);
  } else {
    RtlZeroMemory(&ChannelData->TxRing->Buffer[WriteIndex], Length);
  }

  // Advance the write index, making sure to account for wraparound.
  return (WriteIndex + Length) % ChannelData->TxRingLength;
}
