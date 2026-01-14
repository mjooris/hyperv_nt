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
  IN OUT PHVCHANNEL_DATA  ChannelData,
  IN     ULONG            DebugLevel
  )
{
  ChannelData->DebugLevel = DebugLevel;
}

HYPERV_API
NTSTATUS
HvVmbusChannelOpen(
  IN OUT PHVCHANNEL_DATA      ChannelData,
  IN     ULONG                TxRingLength,
  IN     ULONG                RxRingLength,
  IN     PHVCHANNEL_CALLBACK  Callback OPTIONAL,
  IN     PVOID                CallbackContext OPTIONAL
  )
{
  PHVVMBUS_DATA               vmbusData;
  VMBUS_MESSAGE_OPEN_CHANNEL  openChannelMsg;

  ULONG     rxOffset;
  PUCHAR    ringBuffer;
  ULONG     ringBufferLength;
  ULONG     ringBufferGpadlId;
  NTSTATUS  ntStatus;

  ASSERT(sizeof (VMBUS_RING_BUFFER) == PAGE_SIZE);

  // TODO: Must be below DISPATCH_LEVEL.
  HvDbgPrint("Current IRQL: %u", KeGetCurrentIrql());
  if (KeGetCurrentIrql() >= DISPATCH_LEVEL) {
    return STATUS_INVALID_DEVICE_STATE;
  }

  vmbusData = ChannelData->VmbusData;

  // Ensure channel is not already open. TODO need locks?
  if (ChannelData->IsOpen) {
    return STATUS_INVALID_DEVICE_STATE;
  }

  if ((TxRingLength == 0) ||
    (RxRingLength == 0) ||
    (TxRingLength != ROUND_TO_PAGES(TxRingLength)) ||
    (RxRingLength != ROUND_TO_PAGES(RxRingLength))) {
    return STATUS_INVALID_PARAMETER;
  }

  // Get total ring buffer length.
  // TX and RX headers take one page each.
  ringBufferLength = TxRingLength + RxRingLength + (PAGE_SIZE * 2);

  HvChanDbgPrint(ChannelData, HVCHANNEL_DEBUG_MGMT, "Flags: 0x%X", ChannelData->Flags);
  HvChanDbgPrint(ChannelData, HVCHANNEL_DEBUG_MGMT, "TX: 0x%X, RX: 0x%X, total ring: 0x%X", TxRingLength, RxRingLength, ringBufferLength);

  ntStatus = HvVmbusChannelCreateGpadl(ChannelData, ringBufferLength, &ringBuffer, &ringBufferGpadlId);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  ChannelData->RingBuffer         = ringBuffer;
  ChannelData->RingBufferLength   = ringBufferLength;
  ChannelData->RingBufferGpadlId  = ringBufferGpadlId;
  ChannelData->TxRing             = (PVMBUS_RING_BUFFER) ringBuffer;
  ChannelData->RxRing             = (PVMBUS_RING_BUFFER) (ringBuffer + (TxRingLength + PAGE_SIZE));
  ChannelData->TxRingLength       = TxRingLength;
  ChannelData->RxRingLength       = RxRingLength;

  KeInitializeSpinLock(&ChannelData->TxRingLock);
  KeInitializeSpinLock(&ChannelData->RxRingLock);

  ChannelData->Callback           = Callback;
  ChannelData->CallbackContext    = CallbackContext;

  // Create open channel message.
  openChannelMsg.Header.MessageType     = VmbusMessageTypeOpenChannel;
  openChannelMsg.ChannelId              = ChannelData->ChannelId;
  openChannelMsg.OpenId                 = ChannelData->ChannelId;
  openChannelMsg.RingBufferGpadlId      = ringBufferGpadlId;
  openChannelMsg.RingBufferRxPageOffset = BYTES_TO_PAGES(TxRingLength + PAGE_SIZE);
  openChannelMsg.TargetCpuId            = 0;

  // Send open channel message to Hyper-V.
  ntStatus = HvpVmbusSendMessage(vmbusData, (PVMBUS_MESSAGE) &openChannelMsg);
  if (!NT_SUCCESS(ntStatus)) {
    HvChanDbgPrint(ChannelData, 0, "Failed to open channel");
    return ntStatus;
  }

  // Wait for channel open response.
  ntStatus = KeWaitForSingleObject(
    &vmbusData->OpenChannelResponseEvent,
    Executive,
    KernelMode,
    FALSE,
    &vmbusData->OpenChannelResponseTimeout
  );
  if (ntStatus == STATUS_TIMEOUT) {
    HvChanDbgPrint(ChannelData, 0, "Timed out waiting for VMBus open channel response");
    return ntStatus;
  }

  HvChanDbgPrint(ChannelData, HVCHANNEL_DEBUG_MGMT, "Open result: 0x%X", vmbusData->OpenChannelResponse.Result);
  if (vmbusData->OpenChannelResponse.Result != HV_RESULT_OK) {
    return STATUS_IO_DEVICE_ERROR;
  }
  ChannelData->IsOpen = TRUE;

  return STATUS_SUCCESS;
}

HYPERV_API
NTSTATUS
HvVmbusChannelCreateGpadl(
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
  HvChanDbgPrint(ChannelData, HVCHANNEL_DEBUG_GPADL, "Allocated GPADL ID 0x%X %u pages at va 0x%X, multi: %u",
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
      HvChanDbgPrint(ChannelData, HVCHANNEL_DEBUG_GPADL, "Sent %u pages for GPADL ID 0x%X, %u remaining", pageMsgCount, *GpadlId, pagesRemaining);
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

  HvChanDbgPrint(ChannelData, HVCHANNEL_DEBUG_GPADL, "GPADL creation result: 0x%X", vmbusData->CreateGpadlResponse.Result);
  if (vmbusData->CreateGpadlResponse.Result != HV_RESULT_OK) {
    return STATUS_IO_DEVICE_ERROR;
  }

  RtlZeroMemory(*Buffer, Length);
  return STATUS_SUCCESS;
}

HYPERV_API
NTSTATUS
HvVmbusChannelPeekPacket(
  IN     PHVCHANNEL_DATA  ChannelData,
  IN OUT PVOID            Buffer,
  IN     ULONG            Length
  )
{
  KIRQL irql;

  //
  // Verify at least the requested amount of data is present, plus the shifted packet index.
  //
  KeAcquireSpinLock(&ChannelData->RxRingLock, &irql);
  if (HviVmbusChannelGetRxAvailable(ChannelData) < (Length + sizeof (ULONGLONG))) {
    KeReleaseSpinLock(&ChannelData->RxRingLock, irql);
    return STATUS_NOT_FOUND;
  }

  //
  // Read the requested data from the ring without adjusting the read index.
  //
  HvpVmbusChannelReadRxRing(ChannelData, ChannelData->RxRing->ReadIndex, Length, Buffer, Length);
  KeReleaseSpinLock(&ChannelData->RxRingLock, irql);

  return STATUS_SUCCESS;
}

HYPERV_API
NTSTATUS
HvVmbusChannelReadPacket(
  IN     PHVCHANNEL_DATA      ChannelData,
  IN OUT PVMBUS_PACKET_HEADER Header OPTIONAL,
  IN OUT PVOID                Data,
  IN OUT PULONG               Length
  )
{
  VMBUS_PACKET_HEADER   pktHeader;
  PVMBUS_PACKET_HEADER  pktHeaderPtr;
  ULONG                 pktHeaderLength;
  ULONG                 pktDataLength;
  ULONG                 pktTotalLength;
  ULONG                 rxReadIndexNew;
  KIRQL                 irql;
  NTSTATUS              ntStatus;

  //
  // Peek into the ring and get the packet header.
  //
  if (Header != NULL) {
    pktHeaderPtr = Header;
  } else {
    pktHeaderPtr = &pktHeader;
  }
  ntStatus = HvVmbusChannelPeekPacket(ChannelData, pktHeaderPtr, sizeof (*pktHeaderPtr));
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

  //
  // Check the buffer length is large enough.
  //
  if (*Length < pktDataLength) {
    *Length = pktDataLength;
    return STATUS_INSUFFICIENT_RESOURCES;
  }
  *Length = pktDataLength;

  //
  // Lock the RX ring.
  // Read the rest of the packet data.
  // Read past the shifted read index.
  //
  KeAcquireSpinLock(&ChannelData->RxRingLock, &irql);
  if (HviVmbusChannelGetRxAvailable(ChannelData) < (pktTotalLength + sizeof (ULONGLONG))) {
    KeReleaseSpinLock(&ChannelData->RxRingLock, irql);
    return STATUS_NOT_FOUND;
  }

  rxReadIndexNew = ChannelData->RxRing->ReadIndex;
  HvChanDbgPrint(ChannelData, HVCHANNEL_DEBUG_MSG, "Current RX read index: 0x%X, RX write index: 0x%X",
    ChannelData->RxRing->ReadIndex, ChannelData->RxRing->WriteIndex);

  rxReadIndexNew = HviVmbusChannelSeekRxRing(ChannelData, rxReadIndexNew, sizeof (*pktHeaderPtr));
  rxReadIndexNew = HvpVmbusChannelReadRxRing(ChannelData, rxReadIndexNew, *Length, Data, *Length);
  rxReadIndexNew = HviVmbusChannelSeekRxRing(ChannelData, rxReadIndexNew, sizeof (ULONGLONG));

  //
  // Update the read index.
  //
  ChannelData->RxRing->ReadIndex = rxReadIndexNew;
  HvChanDbgPrint(ChannelData, HVCHANNEL_DEBUG_MSG, "New RX read index: 0x%X, RX write index: 0x%X",
    ChannelData->RxRing->ReadIndex, ChannelData->RxRing->WriteIndex);

  //
  // Unlock the RX ring and notify Hyper-V if required. TODO
  //
  KeReleaseSpinLock(&ChannelData->RxRingLock, irql);

  return STATUS_SUCCESS;
}

HYPERV_API
NTSTATUS
HvVmbusChannelWritePacket(
  IN PHVCHANNEL_DATA    ChannelData,
  IN VMBUS_PACKET_TYPE  PacketType,
  IN BOOLEAN            ResponseRequired,
  IN ULONGLONG          TransactionId,
  IN PVOID              Buffer,
  IN ULONG              Length
  )
{
  VMBUS_PACKET_HEADER   pktHeader;
  ULONG                 pktHeaderLength;
  ULONG                 pktTotalLength;
  ULONG                 pktTotalLengthAligned;
  ULONG                 writeIndex;
  ULONG                 writeIndexNew;
  ULARGE_INTEGER        writeIndexNewShifted;
  KIRQL                 irql;

  //
  // Assemble the VMBus packet header.
  //
  pktHeaderLength       = sizeof (pktHeader);
  pktTotalLength        = pktHeaderLength + Length;
  pktTotalLengthAligned = VMBUS_PACKET_ALIGN(pktTotalLength);

  pktHeader.Type          = PacketType;
  pktHeader.Flags         = ResponseRequired ? VMBUS_PACKET_FLAGS_RESPONSE_REQUIRED : 0;
  pktHeader.TransactionId = TransactionId;
  pktHeader.HeaderLength  = pktHeaderLength >> VMBUS_PACKET_SIZE_SHIFT;
  pktHeader.TotalLength   = pktTotalLengthAligned >> VMBUS_PACKET_SIZE_SHIFT;

  HvChanDbgPrint(ChannelData, HVCHANNEL_DEBUG_MSG, "Packet type %u, flags 0x%X, hdr len 0x%X, total len 0x%X",
    pktHeader.Type, pktHeader.Flags, pktHeaderLength, pktTotalLength);

  //
  // Lock the transmit ring.
  //
  KeAcquireSpinLock(&ChannelData->TxRingLock, &irql);
  
  writeIndex = ChannelData->TxRing->WriteIndex;
  HvChanDbgPrint(ChannelData, HVCHANNEL_DEBUG_MSG, "Current TX read index: 0x%X, TX write index: 0x%X",
    ChannelData->TxRing->ReadIndex, writeIndex);

  //
  // Ensure there is enough space in the transmit ring.
  //
  if (HviVmbusChannelGetTxAvailable(ChannelData) <= (pktTotalLengthAligned + sizeof (writeIndexNewShifted))) {
    KeReleaseSpinLock(&ChannelData->TxRingLock, irql);
    return STATUS_INSUFFICIENT_RESOURCES;
  }

  //
  // Write the packet header, data, and padding to the transmit ring.
  // The index of the newly written packet is written immediately after.
  //
  writeIndexNew                 = writeIndex;
  writeIndexNewShifted.LowPart  = 0;
  writeIndexNewShifted.HighPart = writeIndexNew;

  writeIndexNew = HvpVmbusChannelWriteTxRing(ChannelData, writeIndexNew, &pktHeader, pktHeaderLength);
  writeIndexNew = HvpVmbusChannelWriteTxRing(ChannelData, writeIndexNew, Buffer, Length);
  writeIndexNew = HvpVmbusChannelZeroTxRing(ChannelData, writeIndexNew, pktTotalLengthAligned - pktTotalLength);
  writeIndexNew = HvpVmbusChannelWriteTxRing(ChannelData, writeIndexNew, &writeIndexNewShifted, sizeof (writeIndexNewShifted));

  ChannelData->TxRing->WriteIndex = writeIndexNew;
  HvChanDbgPrint(ChannelData, HVCHANNEL_DEBUG_MSG, "New TX read index: 0x%X, TX write index: 0x%X",
    ChannelData->TxRing->ReadIndex, ChannelData->TxRing->WriteIndex);

  //
  // Unlock the transmit ring and notify Hyper-V if required.
  // Hyper-V only needs to be notified if the ring buffer is changing state from empty to having some amount of data.
  // It does not need notification if the buffer already has some amount of data, and we are just adding more.
  //
  KeReleaseSpinLock(&ChannelData->TxRingLock, irql);
  if ((ChannelData->TxRing->InterruptMask == 0) && (writeIndex == ChannelData->TxRing->ReadIndex)) {
    ChannelData->TxRing->GuestToHostInterruptCount++;
    HvpVmbusChannelSignal(ChannelData);
  }

  return STATUS_SUCCESS;
}
