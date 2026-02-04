//
// vmbus_chan.c
// Hyper-V VMBus driver for Windows NT
//
// VMBus API channel functions
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvvmbus.h"

HYPERV_API
VOID
HvVmbusChannelSetDebug(
  IN HV_HANDLE  ChannelHandle,
  IN ULONG      DebugLevel
  )
{
  ((PHVCHANNEL_DATA)(ChannelHandle))->DebugLevel = DebugLevel;
}

HYPERV_API
VOID
HvVmbusChannelSetStatsDebug(
  IN HV_HANDLE  ChannelHandle,
  IN BOOLEAN    Enable
  )
{
  PHVCHANNEL_DATA channelData;
  LARGE_INTEGER   statsTime;

  channelData = (PHVCHANNEL_DATA) ChannelHandle;
  statsTime.QuadPart = -(100000000);

  channelData->DebugStatsEnable = Enable;
  if (Enable) {
    KeSetTimer(&channelData->DebugStatsTimer, statsTime, &channelData->DebugStatsDpc);
  } else {
    KeCancelTimer(&channelData->DebugStatsTimer);
  }
}

HYPERV_API
ULONG
HvVmbusChannelGetId(
  IN HV_HANDLE ChannelHandle
  )
{
  return ((PHVCHANNEL_DATA)(ChannelHandle))->ChannelId;
}

HYPERV_API
VOID
HvVmbusChannelGetType(
  IN  HV_HANDLE ChannelHandle,
  OUT PHV_GUID  ChannelType
  )
{
  RtlCopyMemory(ChannelType, &((PHVCHANNEL_DATA)(ChannelHandle))->ChannelType, sizeof (*ChannelType));
}

HYPERV_API
VOID
HvVmbusChannelGetInstanceId(
  IN  HV_HANDLE ChannelHandle,
  OUT PHV_GUID  ChannelInstanceId
  )
{
  RtlCopyMemory(ChannelInstanceId, &((PHVCHANNEL_DATA)(ChannelHandle))->InstanceId, sizeof (*ChannelInstanceId));
}

HYPERV_API
NTSTATUS
HvVmbusChannelOpen(
  IN HV_HANDLE            ChannelHandle,
  IN ULONG                TxRingLength,
  IN ULONG                RxRingLength,
  IN PHVCHANNEL_CALLBACK  Callback OPTIONAL,
  IN PVOID                CallbackContext OPTIONAL
  )
{
  PHVCHANNEL_DATA             channelData;
  PHVVMBUS_DATA               vmbusData;
  PVMBUS_MESSAGE_OPEN_CHANNEL openChannelMsg;
  PUCHAR                      ringBuffer;
  ULONG                       ringBufferLength;
  ULONG                       ringBufferGpadlId;
  NTSTATUS                    ntStatus;

  ASSERT(sizeof (VMBUS_RING_BUFFER) == PAGE_SIZE);

  channelData = (PHVCHANNEL_DATA) ChannelHandle;

  // TODO: Must be below DISPATCH_LEVEL.
  HvDebugPrint(1, "Current IRQL: %u", KeGetCurrentIrql());
  if (KeGetCurrentIrql() >= DISPATCH_LEVEL) {
    return STATUS_INVALID_DEVICE_STATE;
  }

  vmbusData = channelData->VmbusData;

  // Ensure channel is not already open. TODO need locks?
  if (channelData->IsOpen) {
    return STATUS_INVALID_DEVICE_STATE;
  }

  if ((TxRingLength == 0) ||
    (RxRingLength == 0) ||
    (TxRingLength != ROUND_TO_PAGES(TxRingLength)) ||
    (RxRingLength != ROUND_TO_PAGES(RxRingLength))) {
    return STATUS_INVALID_PARAMETER;
  }

  //
  // Allocate the open channel message.
  //
  ntStatus = HvAllocateBuffer(sizeof (*openChannelMsg), &openChannelMsg, NULL);
  if (!NT_SUCCESS(ntStatus)) {
    HvChanDebugPrint(channelData, 0, "Failed to allocate open channel message (0x%X)", ntStatus);
    return ntStatus;
  }

  //
  // Setup the ring buffers GPADL.
  // TX and RX headers take one page each.
  //
  ringBufferLength = TxRingLength + RxRingLength + (PAGE_SIZE * 2);

  HvChanDebugPrint(channelData, 1, "Flags: 0x%X", channelData->Flags);
  HvChanDebugPrint(channelData, 1, "TX: 0x%X, RX: 0x%X, total ring: 0x%X", TxRingLength, RxRingLength, ringBufferLength);

  HvChanDebugPrint(channelData, 1, "Creating channel ring GPADL");
  ntStatus = HvVmbusChannelCreateGpadl(ChannelHandle, ringBufferLength, &ringBuffer, &ringBufferGpadlId);
  if (!NT_SUCCESS(ntStatus)) {
    HvChanDebugPrint(channelData, 0, "Failed to create ring buffer GPADL (0x%X)", ntStatus);
    HvFreeBuffer(openChannelMsg, NULL);
    return ntStatus;
  }

  channelData->RingBuffer         = ringBuffer;
  channelData->RingBufferLength   = ringBufferLength;
  channelData->RingBufferGpadlId  = ringBufferGpadlId;
  channelData->TxRing             = (PVMBUS_RING_BUFFER) ringBuffer;
  channelData->RxRing             = (PVMBUS_RING_BUFFER) (ringBuffer + (TxRingLength + PAGE_SIZE));
  channelData->TxRingLength       = TxRingLength;
  channelData->RxRingLength       = RxRingLength;

  KeInitializeSpinLock(&channelData->TxRingLock);
  KeInitializeSpinLock(&channelData->RxRingLock);

  channelData->Callback           = Callback;
  channelData->CallbackContext    = CallbackContext;

  //
  // Keep RX interrupts masked until after the channel opens.
  // Some devices start immediately sending data.
  //
  channelData->RxRing->InterruptMask = 1;

  //
  // Create open channel message and send to Hyper-V.
  //
  RtlZeroMemory(openChannelMsg, sizeof (*openChannelMsg));
  openChannelMsg->Header.MessageType     = VmbusMessageTypeOpenChannel;
  openChannelMsg->ChannelId              = channelData->ChannelId;
  openChannelMsg->OpenId                 = channelData->ChannelId;
  openChannelMsg->RingBufferGpadlId      = ringBufferGpadlId;
  openChannelMsg->RingBufferRxPageOffset = BYTES_TO_PAGES(TxRingLength + PAGE_SIZE);
  openChannelMsg->TargetCpuId            = 0;

  channelData->OpenResponseOpenId = -1;
  channelData->OpenResponseResult = HV_RESULT_FAILURE;

  HvChanDebugPrint(channelData, 1, "Sending open channel %u message Gpadl 0x%X", openChannelMsg->ChannelId, openChannelMsg->RingBufferGpadlId);
  HvResetEvent(&channelData->OpenResponseEvent);
  ntStatus = HvpVmbusSendMessage(vmbusData, (PVMBUS_MESSAGE) openChannelMsg);
  if (!NT_SUCCESS(ntStatus)) {
    HvChanDebugPrint(channelData, 0, "Failed to open channel");
    HvFreeBuffer(openChannelMsg, NULL);
    return ntStatus;
  }

  //
  // Wait for channel open response.
  // If the channel is open, unmask RX interrupts and start processing data.
  //
  if (!HvWaitEvent(&channelData->OpenResponseEvent, VMBUS_TIMEOUT)) {
    HvChanDebugPrint(channelData, 0, "Timed out waiting for VMBus open channel response");
    HvFreeBuffer(openChannelMsg, NULL);
    return STATUS_IO_DEVICE_ERROR;
  }
  HvFreeBuffer(openChannelMsg, NULL);

  if ((channelData->OpenResponseResult != HV_RESULT_OK) || (channelData->OpenResponseOpenId != channelData->ChannelId)) {
    HvChanDebugPrint(channelData, 0, "Failed to open channel; result: 0x%X ID: 0x%X",
      channelData->OpenResponseResult, channelData->OpenResponseOpenId);
    return STATUS_IO_DEVICE_ERROR;
  }
  channelData->IsOpen = TRUE;

  KeSynchronizeExecution(
    vmbusData->InterruptObject,
    (PKSYNCHRONIZE_ROUTINE) HpvVmbusChannelStartRxIsr,
    channelData);

  return STATUS_SUCCESS;
}

HYPERV_API
NTSTATUS
HvVmbusChannelCreateGpadl(
  IN     HV_HANDLE  ChannelHandle,
  IN     ULONG      Length,
     OUT PVOID      *Buffer,
     OUT PULONG     GpadlId
  )
{
  PVOID                             msgBuffer;
  PVMBUS_MESSAGE_CREATE_GPADL       createGpadlMsg;
  PVMBUS_MESSAGE_CREATE_GPADL_PAGES createGpadlPagesMsg;

  PHVCHANNEL_DATA             channelData;
  PHVVMBUS_DATA               vmbusData;
  PHVCHANNEL_GPADL_DATA       gpadlData;
  ULONG                       msgSize;
  PULONG                      mdlPfnPtr;
  ULONG                       pagesRemaining;
  USHORT                      pageCount;
  ULONG                       pageMsgCount;
  BOOLEAN                     multipleMessages;
  NTSTATUS                    ntStatus;

  channelData = (PHVCHANNEL_DATA) ChannelHandle;
  vmbusData   = channelData->VmbusData;

  //
  // Ensure the buffer is page aligned and not too large.
  //
  if ((Length == 0) || (Length != ROUND_TO_PAGES(Length))) {
    return STATUS_INVALID_PARAMETER;
  }
  if (BYTES_TO_PAGES(Length + PAGE_SIZE) > VMBUS_GPADL_MAX_PAGES) {
    return STATUS_INVALID_PARAMETER;
  }

  //
  // Allocate the GPADL buffer.
  //
  ntStatus = HvAllocateBuffer(sizeof (*gpadlData), &gpadlData, NULL);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }
  gpadlData->Length = Length;

  ntStatus = HvAllocateBuffer(gpadlData->Length, &gpadlData->Buffer, &gpadlData->Mdl);
  if (!NT_SUCCESS(ntStatus)) {
    HvFreeBuffer(gpadlData, NULL);
    return ntStatus;
  }
  RtlZeroMemory(gpadlData->Buffer, gpadlData->Length);
  pageCount = (USHORT) ADDRESS_AND_SIZE_TO_SPAN_PAGES(gpadlData->Buffer, gpadlData->Length);

  // TODO: handle multi-MDL.
  if (gpadlData->Mdl->Next != NULL) {
    HvChanDebugPrint(channelData, 0, "MultiMDL not supported yet");
    return STATUS_INVALID_PARAMETER;
  }

  //
  // Assign the GPADL ID.
  //
  gpadlData->Id = HvpVmbusGetNextGpadlId(vmbusData);

  //
  // Allocate temporary buffer for the GPADL messages.
  //
  ntStatus = HvAllocateBuffer(HYPERCALL_MAX_DATA_SIZE, &msgBuffer, NULL);
  if (!NT_SUCCESS(ntStatus)) {
    HvFreeBuffer(gpadlData->Buffer, gpadlData->Mdl);
    HvFreeBuffer(gpadlData, NULL);
    return ntStatus;
  }

  //
  // Determine if multiple messages are required.
  // For small requests, only a single creation message is needed.
  // For larger requests, a creation message + one or more additional messages are needed.
  //
  multipleMessages = pageCount > VMBUS_MESSAGE_CREATE_GPADL_MAX_PFNS;
  HvChanDebugPrint(channelData, 1, "GPADL ID: 0x%X, buffer: 0x%X, %u pages, multi: %u",
    gpadlData->Id, gpadlData->Buffer, pageCount, multipleMessages);

  //
  // Setup the GPADL creation message.
  //
  pageMsgCount = multipleMessages ? VMBUS_MESSAGE_CREATE_GPADL_MAX_PFNS : pageCount;
  msgSize = sizeof (*createGpadlMsg) + (sizeof (ULARGE_INTEGER) * pageMsgCount);

  createGpadlMsg = (PVMBUS_MESSAGE_CREATE_GPADL) msgBuffer;
  createGpadlMsg->Header.MessageType    = VmbusMessageTypeCreateGpadl;
  createGpadlMsg->ChannelId             = channelData->ChannelId;
  createGpadlMsg->GpadlId               = gpadlData->Id;
  createGpadlMsg->RangeCount            = 1;
  createGpadlMsg->TotalRangeArrayLength = sizeof (createGpadlMsg->Range) + (pageCount * sizeof (ULARGE_INTEGER));
  createGpadlMsg->Range.ByteOffset      = 0;
  createGpadlMsg->Range.ByteCount       = Length;

  mdlPfnPtr = MmGetMdlPfnArray(gpadlData->Mdl);
  for (ULONG i = 0; i < pageMsgCount; i++) {
    createGpadlMsg->Range.Pfns[i].LowPart  = *(mdlPfnPtr++);
    createGpadlMsg->Range.Pfns[i].HighPart = 0;
  }

  //
  // Send the GPADL creation message.
  //
  channelData->CreateGpadlResponseResult = HV_RESULT_FAILURE;
  channelData->CreateGpadlResponseGpadlId = VMBUS_GPADL_NULL;
  HvResetEvent(&channelData->CreateGpadlResponseEvent);
  ntStatus = HvpVmbusSendMessageWithSize(vmbusData, (PVMBUS_MESSAGE) createGpadlMsg, msgSize);
  if (!NT_SUCCESS(ntStatus)) {
    HvFreeBuffer(msgBuffer, NULL);
    HvFreeBuffer(gpadlData->Buffer, gpadlData->Mdl);
    HvFreeBuffer(gpadlData, NULL);
    return ntStatus;
  }

  //
  // If required, send the remainder GPADL body messages.
  //
  if (multipleMessages) {
    pagesRemaining = pageCount - pageMsgCount;
    while (pagesRemaining > 0) {
      if (pagesRemaining > VMBUS_MESSAGE_CREATE_GPADL_PAGES_MAX_PFNS) {
        pageMsgCount = VMBUS_MESSAGE_CREATE_GPADL_PAGES_MAX_PFNS;
      } else {
        pageMsgCount = pagesRemaining;
      }

      //
      // Setup the next GPADL pages message.
      //
      msgSize = sizeof (*createGpadlPagesMsg) + (sizeof (ULARGE_INTEGER) * pageMsgCount);
      createGpadlPagesMsg = (PVMBUS_MESSAGE_CREATE_GPADL_PAGES) msgBuffer;
      createGpadlPagesMsg->Header.MessageType   = VmbusMessageTypeCreateGpadlPages;
      createGpadlPagesMsg->GpadlId              = gpadlData->Id;

      for (ULONG i = 0; i < pageMsgCount; i++) {
        createGpadlPagesMsg->Pfns[i].LowPart  = *(mdlPfnPtr++);
        createGpadlPagesMsg->Pfns[i].HighPart = 0;
      }

      //
      // Send the GPADL pages message.
      //
      ntStatus = HvpVmbusSendMessageWithSize(vmbusData, (PVMBUS_MESSAGE) createGpadlPagesMsg, msgSize);
      if (!NT_SUCCESS(ntStatus)) {
        HvFreeBuffer(msgBuffer, NULL);
        HvFreeBuffer(gpadlData->Buffer, gpadlData->Mdl);
        HvFreeBuffer(gpadlData, NULL);
        return ntStatus;
      }

      pagesRemaining -= pageMsgCount;
      HvChanDebugPrint(channelData, 2, "Sent %u pages for GPADL ID 0x%X, %u remaining", pageMsgCount, gpadlData->Id, pagesRemaining);
    }
  }

  HvFreeBuffer(msgBuffer, NULL);

  //
  // Wait for the creation response to be received.
  //
  if (!HvWaitEvent(&channelData->CreateGpadlResponseEvent, VMBUS_TIMEOUT)) {
    HvChanDebugPrint(channelData, 0, "Timed out waiting for VMBus GPADL creation response");
    HvFreeBuffer(gpadlData->Buffer, gpadlData->Mdl);
    HvFreeBuffer(gpadlData, NULL);
    return STATUS_IO_DEVICE_ERROR;
  }

  if ((channelData->CreateGpadlResponseResult != HV_RESULT_OK) || (channelData->CreateGpadlResponseGpadlId != gpadlData->Id)) {
    HvChanDebugPrint(channelData, 0, "Failed to create GPADL with result: 0x%X; or ID mismatch: 0x%X",
      channelData->CreateGpadlResponseResult, channelData->CreateGpadlResponseGpadlId);

    HvFreeBuffer(gpadlData->Buffer, gpadlData->Mdl);
    HvFreeBuffer(gpadlData, NULL);
    return STATUS_IO_DEVICE_ERROR;
  }

  HvChanDebugPrint(channelData, 1, "Created GPADL ID: 0x%X, length: 0x%X", gpadlData->Id, gpadlData->Length);
  InsertTailList(&channelData->GpadlList, &gpadlData->ListEntry);

  *Buffer  = gpadlData->Buffer;
  *GpadlId = gpadlData->Id;
  
  return STATUS_SUCCESS;
}

HYPERV_API
NTSTATUS
HvVmbusChannelPeekPacket(
  IN     HV_HANDLE  ChannelHandle,
  IN OUT PVOID      Buffer,
  IN     ULONG      Length
  )
{
  PHVCHANNEL_DATA channelData;
  KIRQL           irql;

  channelData = (PHVCHANNEL_DATA) ChannelHandle;

  //
  // Verify at least the requested amount of data is present, plus the shifted packet index.
  //
  KeAcquireSpinLock(&channelData->RxRingLock, &irql);
  if (HviVmbusChannelGetRxAvailable(channelData) < (Length + sizeof (ULONGLONG))) {
    KeReleaseSpinLock(&channelData->RxRingLock, irql);
    return STATUS_NOT_FOUND;
  }

  //
  // Read the requested data from the ring without adjusting the read index.
  //
  HvpVmbusChannelReadRxRing(channelData, channelData->RxRing->ReadIndex, Length, Buffer, Length);
  KeReleaseSpinLock(&channelData->RxRingLock, irql);

  return STATUS_SUCCESS;
}

HYPERV_API
NTSTATUS
HvVmbusChannelReadPacket(
  IN     HV_HANDLE            ChannelHandle,
  IN OUT PVMBUS_PACKET_HEADER Header OPTIONAL,
  IN OUT PULONG               HeaderLength OPTIONAL,
  IN OUT PVOID                Data,
  IN OUT PULONG               Length
  )
{
  PHVCHANNEL_DATA       channelData;
  VMBUS_PACKET_HEADER   pktHeader;
  PVMBUS_PACKET_HEADER  pktHeaderPtr;
  ULONG                 pktHeaderLength;
  ULONG                 pktDataLength;
  ULONG                 pktTotalLength;
  ULONG                 readIndexNew;
  KIRQL                 irql;
  NTSTATUS              ntStatus;

  channelData = (PHVCHANNEL_DATA) ChannelHandle;

  //
  // Peek into the ring and get the packet header.
  //
  if (Header != NULL) {
    if ((HeaderLength == NULL) || (*HeaderLength < sizeof (*pktHeaderPtr))) {
      return STATUS_INVALID_PARAMETER;
    }
    pktHeaderPtr = Header;
  } else {
    pktHeaderPtr = &pktHeader;
  }
  ntStatus = HvVmbusChannelPeekPacket(channelData, pktHeaderPtr, sizeof (*pktHeaderPtr));
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  //
  // Ensure packet is valid.
  //
  pktHeaderLength = pktHeaderPtr->HeaderLength << VMBUS_PACKET_SIZE_SHIFT;
  pktTotalLength  = pktHeaderPtr->TotalLength << VMBUS_PACKET_SIZE_SHIFT;
  if ((pktHeaderLength < sizeof (*pktHeaderPtr)) || (pktTotalLength < pktHeaderLength)) {
    return STATUS_IO_DEVICE_ERROR;
  }
  pktDataLength = pktTotalLength - pktHeaderLength;

  HvChanDebugPrint(channelData, 3, "Packet type %u, hdr len: 0x%X, tot len: 0x%X",
    pktHeaderPtr->Type, pktHeaderLength, pktTotalLength);

  //
  // Check the buffer lengths are large enough.
  //
  if (HeaderLength != NULL) {
    if (*HeaderLength < pktHeaderLength) {
      *HeaderLength = pktHeaderLength;
      return STATUS_INSUFFICIENT_RESOURCES;
    }
    *HeaderLength = pktHeaderLength;
  }
  if (*Length < pktDataLength) {
    *Length = pktDataLength;
    return STATUS_INSUFFICIENT_RESOURCES;
  }
  *Length = pktDataLength;

  //
  // Lock the RX ring.
  // Read the header data if the header is larger than a standard header.
  // Read the rest of the packet data.
  // Read past the shifted read index.
  //
  KeAcquireSpinLock(&channelData->RxRingLock, &irql);
  if (HviVmbusChannelGetRxAvailable(channelData) < (pktTotalLength + sizeof (ULONGLONG))) {
    KeReleaseSpinLock(&channelData->RxRingLock, irql);
    return STATUS_NOT_FOUND;
  }

  readIndexNew = channelData->RxRing->ReadIndex;
  HvChanDebugPrint(channelData, 3, "Current RX read index: 0x%X, RX write index: 0x%X",
    channelData->RxRing->ReadIndex, channelData->RxRing->WriteIndex);

  if ((Header != NULL) & (pktHeaderLength > sizeof (*pktHeaderPtr))) {
    readIndexNew = HvpVmbusChannelReadRxRing(channelData, readIndexNew, pktHeaderLength, Header, pktHeaderLength);
  } else {
    readIndexNew = HviVmbusChannelSeekRxRing(channelData, readIndexNew, pktHeaderLength);
  }
  readIndexNew = HvpVmbusChannelReadRxRing(channelData, readIndexNew, *Length, Data, *Length);
  readIndexNew = HviVmbusChannelSeekRxRing(channelData, readIndexNew, sizeof (ULONGLONG));

  //
  // Update the read index.
  //
  channelData->RxRing->ReadIndex = readIndexNew;
 // InterlockedExchange((PLONG) &channelData->RxRing->ReadIndex, (LONG) readIndexNew);
  HvChanDebugPrint(channelData, 3, "New RX read index: 0x%X, RX write index: 0x%X",
    channelData->RxRing->ReadIndex, channelData->RxRing->WriteIndex);

  //
  // Unlock the RX ring and notify Hyper-V if required. TODO
  //
  KeReleaseSpinLock(&channelData->RxRingLock, irql);

  return STATUS_SUCCESS;
}

HYPERV_API
NTSTATUS
HvVmbusChannelWritePacket(
  IN HV_HANDLE          ChannelHandle,
  IN VMBUS_PACKET_TYPE  PacketType,
  IN PVOID              Buffer,
  IN ULONG              Length,
  IN BOOLEAN            ResponseRequired,
  IN ULONGLONG          TransactionId
  )
{
  PHVCHANNEL_DATA       channelData;
  VMBUS_PACKET_HEADER   pktHeader;
  ULONG                 pktHeaderLength;
  ULONG                 pktTotalLength;
  ULONG                 pktTotalLengthAligned;
  ULONG                 writeIndex;
  ULONG                 writeIndexNew;
  ULARGE_INTEGER        writeIndexNewShifted;
  KIRQL                 irql;

  channelData = (PHVCHANNEL_DATA) ChannelHandle;

  //
  // Assemble the VMBus packet header.
  //
  pktHeaderLength       = sizeof (pktHeader);
  pktTotalLength        = pktHeaderLength + Length;
  pktTotalLengthAligned = VMBUS_PACKET_ALIGN(pktTotalLength);

  pktHeader.Type                   = PacketType;
  pktHeader.Flags                  = ResponseRequired ? VMBUS_PACKET_FLAGS_RESPONSE_REQUIRED : 0;
  pktHeader.TransactionId.QuadPart = TransactionId;
  pktHeader.HeaderLength           = (USHORT) (pktHeaderLength >> VMBUS_PACKET_SIZE_SHIFT);
  pktHeader.TotalLength            = (USHORT) (pktTotalLengthAligned >> VMBUS_PACKET_SIZE_SHIFT);

  HvChanDebugPrint(channelData, 3, "Packet type %u, flags 0x%X, hdr len 0x%X, total len 0x%X",
    pktHeader.Type, pktHeader.Flags, pktHeaderLength, pktTotalLength);

  //
  // Lock the transmit ring.
  //
  KeAcquireSpinLock(&channelData->TxRingLock, &irql);
  
  writeIndex = channelData->TxRing->WriteIndex;
  HvChanDebugPrint(channelData, 3, "Current TX read index: 0x%X, TX write index: 0x%X",
    channelData->TxRing->ReadIndex, writeIndex);

  //
  // Ensure there is enough space in the transmit ring.
  //
  if (HviVmbusChannelGetTxAvailable(channelData) <= (pktTotalLengthAligned + sizeof (writeIndexNewShifted))) {
    KeReleaseSpinLock(&channelData->TxRingLock, irql);
    return STATUS_INSUFFICIENT_RESOURCES;
  }

  //
  // Write the packet header, data, and padding to the transmit ring.
  // The index of the newly written packet is written immediately after.
  //
  writeIndexNew                 = writeIndex;
  writeIndexNewShifted.LowPart  = 0;
  writeIndexNewShifted.HighPart = writeIndexNew;

  writeIndexNew = HvpVmbusChannelWriteTxRing(channelData, writeIndexNew, &pktHeader, pktHeaderLength);
  writeIndexNew = HvpVmbusChannelWriteTxRing(channelData, writeIndexNew, Buffer, Length);
  writeIndexNew = HvpVmbusChannelZeroTxRing(channelData, writeIndexNew, pktTotalLengthAligned - pktTotalLength);
  writeIndexNew = HvpVmbusChannelWriteTxRing(channelData, writeIndexNew, &writeIndexNewShifted, sizeof (writeIndexNewShifted));

  MemoryBarrier();
  channelData->TxRing->WriteIndex = writeIndexNew;
  //InterlockedExchange((PLONG) &channelData->TxRing->WriteIndex, (LONG) writeIndexNew);
  HvChanDebugPrint(channelData, 3, "New TX read index: 0x%X, TX write index: 0x%X",
    channelData->TxRing->ReadIndex, channelData->TxRing->WriteIndex);

  //
  // Unlock the transmit ring and notify Hyper-V if required.
  // Hyper-V only needs to be notified if the ring buffer is changing state from empty to having some amount of data.
  // It does not need notification if the buffer already has some amount of data, and we are just adding more.
  //
  KeReleaseSpinLock(&channelData->TxRingLock, irql);

  MemoryBarrier();
  if ((channelData->TxRing->InterruptMask == 0) && (writeIndex == channelData->TxRing->ReadIndex)) {
    channelData->TxRing->GuestToHostInterruptCount++;
    HvpVmbusChannelSignal(channelData);
  }

  return STATUS_SUCCESS;
}

HYPERV_API
NTSTATUS
HvVmbusChannelWriteGpaPacket(
  IN HV_HANDLE  ChannelHandle,
  IN PMDL       Mdl,
  IN PVOID      Buffer,
  IN ULONG      Length,
  IN BOOLEAN    ResponseRequired,
  IN ULONGLONG  TransactionId
  )
{
  PHVCHANNEL_DATA     channelData;
  VMBUS_PACKET_GPA    pkt;
  VMBUS_GPA           vmbusGpa;
  ULONG               pktHeaderLength;
  ULONG               pktTotalLength;
  ULONG               pktTotalLengthAligned;
  ULONG               writeIndex;
  ULONG               writeIndexNew;
  ULARGE_INTEGER      writeIndexNewShifted;
  ULONG               gpaCount;
  ULONG               pageCount;
  ULONG               mdlLength;
  PULONG              pfnPtr;
  KIRQL               irql;

  channelData = (PHVCHANNEL_DATA) ChannelHandle;

  //
  // Get total amount of pages.
  //
  gpaCount = 0;
  for (PMDL currMdl = Mdl; currMdl != NULL; currMdl = currMdl->Next) {
    gpaCount += ADDRESS_AND_SIZE_TO_SPAN_PAGES(MmGetMdlVirtualAddress(currMdl), MmGetMdlByteCount(currMdl));
  }

  //
  // Assemble the VMBus packet header.
  //
  pktHeaderLength       = sizeof (pkt) + (sizeof (VMBUS_GPA) * gpaCount);
  pktTotalLength        = pktHeaderLength + Length;
  pktTotalLengthAligned = VMBUS_PACKET_ALIGN(pktTotalLength);

  pkt.Header.Type                   = VmbusPacketTypeDataUsingGpaDirect;
  pkt.Header.Flags                  = ResponseRequired ? VMBUS_PACKET_FLAGS_RESPONSE_REQUIRED : 0;
  pkt.Header.HeaderLength           = (USHORT) (pktHeaderLength >> VMBUS_PACKET_SIZE_SHIFT);
  pkt.Header.TotalLength            = (USHORT) (pktTotalLengthAligned >> VMBUS_PACKET_SIZE_SHIFT);
  pkt.Header.TransactionId.QuadPart = TransactionId;
  pkt.GpaCount                      = gpaCount;

  HvChanDebugPrint(channelData, 3, "GPA packet hdr len 0x%X, total len 0x%X, %u GPAs",
    pktHeaderLength, pktTotalLength, gpaCount);

  //
  // Lock the transmit ring.
  //
  KeAcquireSpinLock(&channelData->TxRingLock, &irql);
  
  writeIndex = channelData->TxRing->WriteIndex;
  HvChanDebugPrint(channelData, 3, "Current TX read index: 0x%X, TX write index: 0x%X",
    channelData->TxRing->ReadIndex, writeIndex);

  //
  // Ensure there is enough space in the transmit ring.
  //
  if (HviVmbusChannelGetTxAvailable(channelData) <= (pktTotalLengthAligned + sizeof (writeIndexNewShifted))) {
    KeReleaseSpinLock(&channelData->TxRingLock, irql);
    return STATUS_INSUFFICIENT_RESOURCES;
  }

  //
  // Write the packet header to the transmit ring.
  //
  writeIndexNew                 = writeIndex;
  writeIndexNewShifted.LowPart  = 0;
  writeIndexNewShifted.HighPart = writeIndexNew;

  writeIndexNew = HvpVmbusChannelWriteTxRing(channelData, writeIndexNew, &pkt, sizeof (pkt));

  for (PMDL currMdl = Mdl; currMdl != NULL; currMdl = currMdl->Next) {
    mdlLength = MmGetMdlByteCount(currMdl);
    pageCount = ADDRESS_AND_SIZE_TO_SPAN_PAGES(MmGetMdlVirtualAddress(currMdl), mdlLength);
    pfnPtr = MmGetMdlPfnArray(currMdl);
    for (ULONG i = 0; i < pageCount; i++, pfnPtr++) {
      vmbusGpa.Offset = (i == 0) ? MmGetMdlByteOffset(currMdl) : 0;
      vmbusGpa.Length = (mdlLength < PAGE_SIZE) ? mdlLength : PAGE_SIZE;
      vmbusGpa.Pfn = *pfnPtr;

      HvChanDebugPrint(channelData, 3, "PFN 0x%X, offset: 0x%X, length: 0x%X",
        (ULONG) vmbusGpa.Pfn, vmbusGpa.Offset, vmbusGpa.Length);
      writeIndexNew = HvpVmbusChannelWriteTxRing(channelData, writeIndexNew, &vmbusGpa, sizeof (vmbusGpa));

      mdlLength -= vmbusGpa.Length;
    }
  }

  //
  // Write the data and padding to the transmit ring.
  // The index of the newly written packet is written immediately after.
  //
  writeIndexNew = HvpVmbusChannelWriteTxRing(channelData, writeIndexNew, Buffer, Length);
  writeIndexNew = HvpVmbusChannelZeroTxRing(channelData, writeIndexNew, pktTotalLengthAligned - pktTotalLength);
  writeIndexNew = HvpVmbusChannelWriteTxRing(channelData, writeIndexNew, &writeIndexNewShifted, sizeof (writeIndexNewShifted));

  MemoryBarrier();
  channelData->TxRing->WriteIndex = writeIndexNew;
 // InterlockedExchange((PLONG) &channelData->TxRing->WriteIndex, (LONG) writeIndexNew);
  HvChanDebugPrint(channelData, 3, "New TX read index: 0x%X, TX write index: 0x%X, imask: 0x%X",
    channelData->TxRing->ReadIndex, channelData->TxRing->WriteIndex, channelData->TxRing->InterruptMask);

  //
  // Unlock the transmit ring and notify Hyper-V if required.
  // Hyper-V only needs to be notified if the ring buffer is changing state from empty to having some amount of data.
  // It does not need notification if the buffer already has some amount of data, and we are just adding more.
  //
  KeReleaseSpinLock(&channelData->TxRingLock, irql);

  MemoryBarrier();
  if ((channelData->TxRing->InterruptMask == 0) && (writeIndex == channelData->TxRing->ReadIndex)) {
    channelData->TxRing->GuestToHostInterruptCount++;
    HvpVmbusChannelSignal(channelData);
  }

  return STATUS_SUCCESS;
}
