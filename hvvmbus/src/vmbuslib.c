//
// vmbuslib.c
// Hyper-V VMBus driver for Windows NT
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
  PHVVMBUS_DATA         vmbusData;
  KIRQL                 irql;
  NTSTATUS              ntStatus;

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
VOID
HvVmbusChannelSetDebug(
  IN OUT PHVCHANNEL_DATA  ChannelData,
  IN     BOOLEAN          DebugPrint,
  IN     BOOLEAN          DebugVerbosePrint
  )
{
  ChannelData->DebugPrint        = DebugPrint;
  ChannelData->DebugVerbosePrint = DebugVerbosePrint;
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

  HvChanDbgPrint(ChannelData, "Flags: 0x%X", ChannelData->Flags);
  HvChanDbgPrint(ChannelData, "TX: 0x%X, RX: 0x%X, total ring: 0x%X", TxRingLength, RxRingLength, ringBufferLength);

  ntStatus = HvpVmbusCreateGpadl(ChannelData, ringBufferLength, &ringBuffer, &ringBufferGpadlId);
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
    HvChanDbgPrint(ChannelData, "Failed to open channel");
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
    HvChanDbgPrint(ChannelData, "Timed out waiting for VMBus open channel response");
    return ntStatus;
  }

  HvChanDbgPrint(ChannelData, "Open result: 0x%X", vmbusData->OpenChannelResponse.Result);
  if (vmbusData->OpenChannelResponse.Result != HV_RESULT_OK) {
    return STATUS_IO_DEVICE_ERROR;
  }
  ChannelData->IsOpen = TRUE;

  return STATUS_SUCCESS;
}

HYPERV_API
NTSTATUS
HvVmbusChannelGetAvailablePacket(
  IN  PHVCHANNEL_DATA     ChannelData,
  OUT PVMBUS_PACKET_TYPE  Type OPTIONAL,
  OUT PULONG              HeaderLength OPTIONAL,
  OUT PULONG              DataLength OPTIONAL
  )
{
  VMBUS_PACKET_HEADER   pktHeader;
  ULONG                 pktHeaderLength;
  ULONG                 pktDataLength;

  // Verify there is data to read.
  if (ChannelData->RxRing->ReadIndex == ChannelData->RxRing->WriteIndex) {
    return STATUS_NOT_FOUND;
  }

  // Skip packet read if all params were not specified.
  if ((Type == NULL) && (HeaderLength == NULL) && (DataLength == NULL)) {
    return STATUS_SUCCESS;
  }

  // Read the packet header.
  HvpVmbusChannelReadRxRing(ChannelData, ChannelData->RxRing->ReadIndex, sizeof (pktHeader), &pktHeader, sizeof (pktHeader));
  pktHeaderLength = pktHeader.HeaderLength << VMBUS_PACKET_SIZE_SHIFT;
  pktDataLength   = (pktHeader.TotalLength << VMBUS_PACKET_SIZE_SHIFT) - pktHeaderLength;
  HvChanDbgVerbosePrint(ChannelData, "Packet type %u at read index 0x%X, hdr sz: %u, dat sz: %u",
    pktHeader.Type, ChannelData->RxRing->ReadIndex, pktHeaderLength, pktDataLength);

  if (Type != NULL) {
    *Type  = pktHeader.Type;
  }
  if (HeaderLength != NULL) {
    *HeaderLength = pktHeaderLength;
  }
  if (DataLength != NULL) {
    *DataLength = pktDataLength;
  }

  return STATUS_SUCCESS;
}

HYPERV_API
NTSTATUS
HvVmbusChannelReadPacket(
  IN     PHVCHANNEL_DATA  ChannelData,
  IN OUT PVOID            Header OPTIONAL,
  IN OUT PULONG           HeaderLength OPTIONAL,
  IN OUT PVOID            Buffer,
  IN OUT PULONG           Length
  )
{
  VMBUS_PACKET_HEADER   pktHeader;
  ULONG                 pktHeaderLength;
  ULONG                 pktDataLength;
  ULONG                 dataReadLength;
  ULONG                 rxReadIndexNew;
  ULARGE_INTEGER        rxReadIndexShifted;

  // Verify there is data to read.
  if (ChannelData->RxRing->ReadIndex == ChannelData->RxRing->WriteIndex) {
    return STATUS_NOT_FOUND;
  }
  HvChanDbgVerbosePrint(ChannelData, "Current RX read index: 0x%X, current RX write index: 0x%X",
    ChannelData->RxRing->ReadIndex, ChannelData->RxRing->WriteIndex);

  // Read the packet header.
  HvpVmbusChannelReadRxRing(ChannelData, ChannelData->RxRing->ReadIndex, sizeof (pktHeader), &pktHeader, sizeof (pktHeader));
  pktHeaderLength = pktHeader.HeaderLength << VMBUS_PACKET_SIZE_SHIFT;
  pktDataLength   = (pktHeader.TotalLength << VMBUS_PACKET_SIZE_SHIFT) - pktHeaderLength;

  rxReadIndexNew = ChannelData->RxRing->ReadIndex;

  // Read the packet header.
  if (Header != NULL) {
    if (*HeaderLength > pktHeaderLength) {
      *HeaderLength = pktHeaderLength;
    }
    rxReadIndexNew = HvpVmbusChannelReadRxRing(ChannelData, rxReadIndexNew, pktHeaderLength, Header, *HeaderLength);
  } else {
    rxReadIndexNew = HvpVmbusChannelSeekRxRing(ChannelData, rxReadIndexNew, pktHeaderLength);
  }

  // Read the packet data.
  if (*Length > pktDataLength) {
    *Length = pktDataLength;
  }
  rxReadIndexNew = HvpVmbusChannelReadRxRing(ChannelData, rxReadIndexNew, pktDataLength, Buffer, *Length);

  // Get the shifted read index. TODO does this need to be used anywhere.
  rxReadIndexNew = HvpVmbusChannelReadRxRing(ChannelData, rxReadIndexNew, sizeof (rxReadIndexShifted), &rxReadIndexShifted, sizeof (rxReadIndexShifted));

  // Update the read index.
  ChannelData->RxRing->ReadIndex = rxReadIndexNew;
  HvChanDbgVerbosePrint(ChannelData, "New RX read index: 0x%X, new RX write index: 0x%X",
    ChannelData->RxRing->ReadIndex, ChannelData->RxRing->WriteIndex);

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
  ULONG                 writeIndexOld;
  ULONG                 writeIndexNew;
  ULARGE_INTEGER        writeIndexShifted;

  HvChanDbgVerbosePrint(ChannelData, "Current TX read index: 0x%X, current TX write index: 0x%X",
    ChannelData->TxRing->ReadIndex, ChannelData->TxRing->WriteIndex);

  pktHeaderLength = sizeof (pktHeader);
  pktTotalLength  = pktHeaderLength + Length;
  pktTotalLengthAligned = VMBUS_PACKET_ALIGN(pktTotalLength);

  pktHeader.Type          = PacketType;
  pktHeader.Flags         = ResponseRequired ? VMBUS_PACKET_FLAGS_RESPONSE_REQUIRED : 0;
  pktHeader.TransactionId = TransactionId;
  pktHeader.HeaderLength  = pktHeaderLength >> VMBUS_PACKET_SIZE_SHIFT;
  pktHeader.TotalLength   = pktTotalLengthAligned >> VMBUS_PACKET_SIZE_SHIFT;

  HvChanDbgVerbosePrint(ChannelData, "Packet type %u, flags 0x%X, hdr len 0x%X, total len 0x%X",
    pktHeader.Type, pktHeader.Flags, pktHeaderLength, pktTotalLength);

  writeIndexOld               = ChannelData->TxRing->WriteIndex;
  writeIndexNew               = writeIndexOld;
  writeIndexShifted.LowPart   = 0;
  writeIndexShifted.HighPart  = writeIndexOld;

  writeIndexNew = HvpVmbusChannelWriteTxRing(ChannelData, writeIndexNew, &pktHeader, pktHeaderLength);
  writeIndexNew = HvpVmbusChannelWriteTxRing(ChannelData, writeIndexNew, Buffer, Length);
  writeIndexNew = HvpVmbusChannelZeroTxRing(ChannelData, writeIndexNew, pktTotalLengthAligned - pktTotalLength);
  writeIndexNew = HvpVmbusChannelWriteTxRing(ChannelData, writeIndexNew, &writeIndexShifted, sizeof (writeIndexShifted));

  // Update write index and notify Hyper-V if required.
  // Hyper-V only needs to be notified if the ring buffer is changing state from empty to having some amount of data.
  // It does not need notification if the buffer already has some amount of data, and we are just adding more.
  ChannelData->TxRing->WriteIndex = writeIndexNew;

  HvChanDbgVerbosePrint(ChannelData, "New TX read index: 0x%X, new TX write index: 0x%X",
    ChannelData->TxRing->ReadIndex, ChannelData->TxRing->WriteIndex);
  
  if ((ChannelData->TxRing->InterruptMask == 0) && (writeIndexOld == ChannelData->TxRing->ReadIndex)) {
    ChannelData->TxRing->GuestToHostInterruptCount++;
    HvpVmbusChannelSignal(ChannelData);
  }

  return STATUS_SUCCESS;
}
