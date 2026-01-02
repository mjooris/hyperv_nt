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
  OUT PDEVICE_OBJECT *DeviceObject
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
    DeviceObject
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
HvVmbusGetNextChannelDeviceObject(
  IN     PDEVICE_OBJECT DeviceObject,
  IN     GUID ChannelType,
  IN OUT PULONG ChannelId,
     OUT PDEVICE_OBJECT *ChannelDeviceObject
  )
{
  PHVVMBUS_DATA         vmbusData;
  PHVVMBUS_CHANNEL_DATA vmbusChannelData;
  KIRQL                 irql;
  NTSTATUS              ntStatus;

  vmbusData = HvpVmbusGetVmbusData(DeviceObject);
  if (vmbusData == NULL) {
    return STATUS_INVALID_DEVICE_REQUEST;
  }

  HvKdPrint("Start channel ID: %u, matching type: %08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
    *ChannelId, ChannelType.Data1, ChannelType.Data2, ChannelType.Data3,
    ChannelType.Data4[0], ChannelType.Data4[1], ChannelType.Data4[2], ChannelType.Data4[3],
    ChannelType.Data4[4], ChannelType.Data4[5], ChannelType.Data4[6], ChannelType.Data4[7]
  );

  // Search for the next matching channel.
  vmbusChannelData = NULL;
  KeAcquireSpinLock(&vmbusData->ChannelMapLock, &irql);
  for (ULONG i = *ChannelId; i < ARRAYSIZE(vmbusData->ChannelMap); i++) {
    if ((vmbusData->ChannelMap[i] != NULL) &&
      (RtlCompareMemory(&vmbusData->ChannelMap[i]->ChannelType, &ChannelType, sizeof (ChannelType)) == sizeof (ChannelType))) {
      vmbusChannelData = vmbusData->ChannelMap[i];
      break;
    }
  }
  KeReleaseSpinLock(&vmbusData->ChannelMapLock, irql);

  if (vmbusChannelData == NULL) {
    return STATUS_NOT_FOUND;
  }

  HvKdPrint("Found channel %u, device 0x%X", vmbusChannelData->ChannelId, vmbusChannelData->DeviceObject);

  *ChannelId           = vmbusChannelData->ChannelId;
  *ChannelDeviceObject = vmbusChannelData->DeviceObject;
  return STATUS_SUCCESS;
}

HYPERV_API
NTSTATUS
HvVmbusChannelOpen(
  IN PDEVICE_OBJECT DeviceObject,
  IN ULONG TxLength,
  IN ULONG RxLength
  )
{
  PHVVMBUS_DATA               vmbusData;
  PHVVMBUS_CHANNEL_DATA       vmbusChannelData;
  VMBUS_MESSAGE_OPEN_CHANNEL  openChannelMsg;

  ULONG     rxOffset;
  PUCHAR    ringBuffer;
  ULONG     ringBufferLength;
  ULONG     ringBufferGpadlId;
  NTSTATUS  ntStatus;

  // TODO: Must be below DISPATCH_LEVEL.
  HvKdPrint("Current IRQL: %u", KeGetCurrentIrql());
  if (KeGetCurrentIrql() >= DISPATCH_LEVEL) {
    return STATUS_INVALID_DEVICE_STATE;
  }

  ASSERT(sizeof (VMBUS_RING_BUFFER) == PAGE_SIZE);

  vmbusChannelData = HvpVmbusChannelGetVmbusChannelData(DeviceObject);
  if (vmbusChannelData == NULL) {
    return STATUS_INVALID_DEVICE_REQUEST;
  }
  vmbusData = vmbusChannelData->VmbusData;

  // Ensure channel is not already open. TODO need locks?
  if (vmbusChannelData->IsOpen) {
    return STATUS_INVALID_DEVICE_STATE;
  }

  if ((TxLength == 0) || (RxLength == 0) ||
    (TxLength != ROUND_TO_PAGES(TxLength)) || (RxLength != ROUND_TO_PAGES(RxLength))) {
    return STATUS_INVALID_PARAMETER;
  }

  // Get total ring buffer length.
  // TX and RX headers take one page each.
  ringBufferLength = TxLength + RxLength + (PAGE_SIZE * 2);

  HvKdPrint("Opening channel %u, flags: 0x%X", vmbusChannelData->ChannelId, vmbusChannelData->Flags);
  HvKdPrint("  TX: 0x%X, RX: 0x%X, total ring: 0x%X", TxLength, RxLength, ringBufferLength);

  ntStatus = HvpVmbusCreateGpadl(vmbusChannelData, ringBufferLength, &ringBuffer, &ringBufferGpadlId);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  vmbusChannelData->RingBuffer        = ringBuffer;
  vmbusChannelData->RingBufferLength  = ringBufferLength;
  vmbusChannelData->RingBufferGpadlId = ringBufferGpadlId;
  vmbusChannelData->TxRing            = (PVMBUS_RING_BUFFER) ringBuffer;
  vmbusChannelData->RxRing            = (PVMBUS_RING_BUFFER) (ringBuffer + (TxLength + PAGE_SIZE));
  vmbusChannelData->TxRingLength      = TxLength;
  vmbusChannelData->RxRingLength      = RxLength;

  // Create open channel message.
  openChannelMsg.Header.MessageType     = VmbusMessageTypeOpenChannel;
  openChannelMsg.ChannelId              = vmbusChannelData->ChannelId;
  openChannelMsg.OpenId                 = vmbusChannelData->ChannelId;
  openChannelMsg.RingBufferGpadlId      = ringBufferGpadlId;
  openChannelMsg.RingBufferRxPageOffset = BYTES_TO_PAGES(TxLength + PAGE_SIZE);
  openChannelMsg.TargetCpuId            = 0;

  // Send open channel message to Hyper-V.
  ntStatus = HvpVmbusSendMessage(vmbusData, (PVMBUS_MESSAGE) &openChannelMsg);
  if (!NT_SUCCESS(ntStatus)) {
    HvKdPrint("Failed to open channel");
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
    HvKdPrint("Timed out waiting for VMBus open channel response");
    return ntStatus;
  }

  HvKdPrint("Channel %u open result: 0x%X", vmbusChannelData->ChannelId, vmbusData->OpenChannelResponse.Result);

  if (vmbusData->OpenChannelResponse.Result != HV_RESULT_OK) {
    return STATUS_IO_DEVICE_ERROR;
  }
  vmbusChannelData->IsOpen            = TRUE;

  return STATUS_SUCCESS;
}

HYPERV_API
NTSTATUS
HvVmbusChannelRegisterEventCallback(
  IN  PDEVICE_OBJECT            DeviceObject,
  IN  PHVCHANNEL_EVENT_CALLBACK Callback,
  IN  PVOID                     Context1 OPTIONAL,
  IN  PVOID                     Context2 OPTIONAL
  )
{
  PHVVMBUS_CHANNEL_DATA vmbusChannelData;
  KIRQL                 irql;

  vmbusChannelData = HvpVmbusChannelGetVmbusChannelData(DeviceObject);
  if (vmbusChannelData == NULL) {
    return STATUS_INVALID_DEVICE_REQUEST;
  }

  // Set the callback info.
  KeAcquireSpinLock(&vmbusChannelData->SpinLock, &irql);
  vmbusChannelData->EventCallback         = Callback;
  vmbusChannelData->EventCallbackContext1 = Context1;
  vmbusChannelData->EventCallbackContext2 = Context2;
  KeReleaseSpinLock(&vmbusChannelData->SpinLock, irql);

  return STATUS_SUCCESS;
}

HYPERV_API
NTSTATUS
HvVmbusChannelGetAvailablePacket(
  IN  PDEVICE_OBJECT      DeviceObject,
  OUT PVMBUS_PACKET_TYPE  Type OPTIONAL,
  OUT PULONG              HeaderLength OPTIONAL,
  OUT PULONG              DataLength OPTIONAL
  )
{
  PHVVMBUS_CHANNEL_DATA   vmbusChannelData;
  VMBUS_PACKET_HEADER     pktHeader;
  ULONG                   pktHeaderLength;
  ULONG                   pktDataLength;

  vmbusChannelData = HvpVmbusChannelGetVmbusChannelData(DeviceObject);
  if (vmbusChannelData == NULL) {
    return STATUS_INVALID_DEVICE_REQUEST;
  }

  // Verify there is data to read.
  if (vmbusChannelData->RxRing->ReadIndex == vmbusChannelData->RxRing->WriteIndex) {
    return STATUS_NOT_FOUND;
  }

  // Skip packet read if all params were not specified.
  if ((Type == NULL) && (HeaderLength == NULL) && (DataLength == NULL)) {
    return STATUS_SUCCESS;
  }

  // Read the packet header.
  HvpVmbusChannelReadRxRing(vmbusChannelData, vmbusChannelData->RxRing->ReadIndex, sizeof (pktHeader), &pktHeader, sizeof (pktHeader));
  pktHeaderLength = pktHeader.HeaderLength << VMBUS_PACKET_SIZE_SHIFT;
  pktDataLength   = (pktHeader.TotalLength << VMBUS_PACKET_SIZE_SHIFT) - pktHeaderLength;
  HvKdPrint("Packet type %u at read index 0x%X, hdr sz: %u, dat sz: %u", pktHeader.Type, vmbusChannelData->RxRing->ReadIndex, pktHeaderLength, pktDataLength);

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
  IN      PDEVICE_OBJECT  DeviceObject,
  IN OUT  PVOID           Header OPTIONAL,
  IN OUT  PULONG          HeaderLength OPTIONAL,
  IN OUT  PVOID           Buffer,
  IN OUT  PULONG          Length
  )
{
  PHVVMBUS_CHANNEL_DATA   vmbusChannelData;
  VMBUS_PACKET_HEADER     pktHeader;
  ULONG                   pktHeaderLength;
  ULONG                   pktDataLength;
  ULONG                   dataReadLength;
  ULONG                   rxReadIndexNew;
  ULARGE_INTEGER          rxReadIndexShifted;

  vmbusChannelData = HvpVmbusChannelGetVmbusChannelData(DeviceObject);
  if (vmbusChannelData == NULL) {
    return STATUS_INVALID_DEVICE_REQUEST;
  }

  // Verify there is data to read.
  if (vmbusChannelData->RxRing->ReadIndex == vmbusChannelData->RxRing->WriteIndex) {
    return STATUS_NOT_FOUND;
  }
  HvKdPrint("Current RX read index: 0x%X, current RX write index: 0x%X", vmbusChannelData->RxRing->ReadIndex, vmbusChannelData->RxRing->WriteIndex);

  // Read the packet header.
  HvpVmbusChannelReadRxRing(vmbusChannelData, vmbusChannelData->RxRing->ReadIndex, sizeof (pktHeader), &pktHeader, sizeof (pktHeader));
  pktHeaderLength = pktHeader.HeaderLength << VMBUS_PACKET_SIZE_SHIFT;
  pktDataLength   = (pktHeader.TotalLength << VMBUS_PACKET_SIZE_SHIFT) - pktHeaderLength;

  rxReadIndexNew = vmbusChannelData->RxRing->ReadIndex;

  // Read the packet header.
  if (Header != NULL) {
    if (*HeaderLength > pktHeaderLength) {
      *HeaderLength = pktHeaderLength;
    }
    rxReadIndexNew = HvpVmbusChannelReadRxRing(vmbusChannelData, rxReadIndexNew, pktHeaderLength, Header, *HeaderLength);
  } else {
    rxReadIndexNew = HvpVmbusChannelSeekRxRing(vmbusChannelData, rxReadIndexNew, pktHeaderLength);
  }

  // Read the packet data.
  if (*Length > pktDataLength) {
    *Length = pktDataLength;
  }
  rxReadIndexNew = HvpVmbusChannelReadRxRing(vmbusChannelData, rxReadIndexNew, pktDataLength, Buffer, *Length);

  // Get the shifted read index. TODO does this need to be used anywhere.
  rxReadIndexNew = HvpVmbusChannelReadRxRing(vmbusChannelData, rxReadIndexNew, sizeof (rxReadIndexShifted), &rxReadIndexShifted, sizeof (rxReadIndexShifted));

  // Update the read index.
  vmbusChannelData->RxRing->ReadIndex = rxReadIndexNew;
  HvKdPrint("New RX read index: 0x%X, new RX write index: 0x%X", vmbusChannelData->RxRing->ReadIndex, vmbusChannelData->RxRing->WriteIndex);

  return STATUS_SUCCESS;
}

HYPERV_API
NTSTATUS
HvVmbusChannelWritePacket(
  IN  PDEVICE_OBJECT    DeviceObject,
  IN  VMBUS_PACKET_TYPE PacketType,
  IN  BOOLEAN           ResponseRequired,
  IN  ULONGLONG         TransactionId,
  IN  PVOID             Buffer,
  IN  ULONG             Length
  )
{
  PHVVMBUS_CHANNEL_DATA vmbusChannelData;
  VMBUS_PACKET_HEADER   pktHeader;
  ULONG                 pktHeaderLength;
  ULONG                 pktTotalLength;
  ULONG                 pktTotalLengthAligned;
  ULONG                 writeIndexOld;
  ULONG                 writeIndexNew;
  ULARGE_INTEGER        writeIndexShifted;

  vmbusChannelData = HvpVmbusChannelGetVmbusChannelData(DeviceObject);
  if (vmbusChannelData == NULL) {
    return STATUS_INVALID_DEVICE_REQUEST;
  }

  pktHeaderLength = sizeof (pktHeader);
  pktTotalLength  = pktHeaderLength + Length;
  pktTotalLengthAligned = VMBUS_PACKET_ALIGN(pktTotalLength);

  pktHeader.Type          = PacketType;
  pktHeader.Flags         = ResponseRequired ? VMBUS_PACKET_FLAGS_RESPONSE_REQUIRED : 0;
  pktHeader.TransactionId = TransactionId;
  pktHeader.HeaderLength  = pktHeaderLength >> VMBUS_PACKET_SIZE_SHIFT;
  pktHeader.TotalLength   = pktTotalLengthAligned >> VMBUS_PACKET_SIZE_SHIFT;

  HvKdPrint("Packet type %u, flags 0x%X, trans %llu, hdr len 0x%X, total len 0x%X",
    pktHeader.Type, pktHeader.Flags, pktHeader.TransactionId, pktHeaderLength, pktTotalLength);

  writeIndexOld = vmbusChannelData->TxRing->WriteIndex;
  writeIndexNew = writeIndexOld;
  writeIndexShifted.LowPart = 0;
  writeIndexShifted.HighPart = writeIndexOld;

  writeIndexNew = HvpVmbusChannelWriteTxRing(vmbusChannelData, writeIndexNew, &pktHeader, pktHeaderLength);
  writeIndexNew = HvpVmbusChannelWriteTxRing(vmbusChannelData, writeIndexNew, Buffer, Length);
  writeIndexNew = HvpVmbusChannelZeroTxRing(vmbusChannelData, writeIndexNew, pktTotalLengthAligned - pktTotalLength);
  writeIndexNew = HvpVmbusChannelWriteTxRing(vmbusChannelData, writeIndexNew, &writeIndexShifted, sizeof (writeIndexShifted));
  
 // HvKdPrint("TX ridx: 0x%X, old TX widx: 0x%X", vmbusChannelData->RingTx->ReadIndex, writeIndexOld);
 // HvKdPrint("TX imask: 0x%X, RX imask: 0x%X, channel: %u", vmbusChannelData->RingTx->InterruptMask, vmbusChannelData->RingRx->InterruptMask, vmbusChannelData->ChannelId);

  // Update write index and notify Hyper-V if required.
  // Hyper-V only needs to be notified if the ring buffer is changing state from empty to having some amount of data.
  // It does not need notification if the buffer already has some amount of data, and we are just adding more.
  vmbusChannelData->TxRing->WriteIndex = writeIndexNew;
  
  if ((vmbusChannelData->TxRing->InterruptMask == 0) && (writeIndexOld == vmbusChannelData->TxRing->ReadIndex)) {
    vmbusChannelData->TxRing->GuestToHostInterruptCount++;
    HvpVmbusChannelSignal(vmbusChannelData);
  }

  return STATUS_SUCCESS;
}
