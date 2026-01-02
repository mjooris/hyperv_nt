//
// heartbeat.c
// Hyper-V Heartbeat driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "heartbeat.h"

static VMBUS_VERSION mHvIcHeartbeatVersions[] = {
  HV_HEARTBEAT_VERSION_V3,
  HV_HEARTBEAT_VERSION_V1
};

VOID
HvpHeartbeatEventCallback(
  IN  PHV_HEARTBEAT_DATA  HeartbeatData,
  IN  PVOID               Context2
  )
{
  VMBUS_PACKET_HEADER       pktHeader;
  ULONG                     pktHeaderLength;
  PHV_IC_MESSAGE_HEARTBEAT  heartbeatMsg;
  ULONG                     heartbeatMsgLength;
  NTSTATUS                  ntStatus;

  //
  // Handle pending packets.
  //
  while (NT_SUCCESS(HvVmbusChannelGetAvailablePacket(HeartbeatData->VmbusChannelDeviceObject, NULL, NULL, NULL))) {
    //
    // Read the packet.
    //
    pktHeaderLength = sizeof (pktHeader);
    heartbeatMsg = (PHV_IC_MESSAGE_HEARTBEAT) HeartbeatData->PacketBuffer;
    heartbeatMsgLength = HeartbeatData->PacketBufferLength;
    ntStatus = HvVmbusChannelReadPacket(
      HeartbeatData->VmbusChannelDeviceObject,
      &pktHeader,
      &pktHeaderLength,
      heartbeatMsg,
      &heartbeatMsgLength
    );
    if (!NT_SUCCESS(ntStatus)) {
      HvKdPrint("got an error 0x%X", ntStatus);
      return;
    }

    HvKdPrint("Got VMBus packet type %u, length %u, IC type %u", pktHeader.Type, heartbeatMsgLength, heartbeatMsg->Header.Type);
    switch (heartbeatMsg->Header.Type) {
      case HvIcMessageTypeNegotiate:
        ntStatus = HvpIcProcessNegotiateMessage(
          &heartbeatMsg->Negotiate,
          mHvIcHeartbeatVersions,
          ARRAYSIZE (mHvIcHeartbeatVersions),
          &HeartbeatData->MessageVersion
        );
        if (!NT_SUCCESS(ntStatus)) {
          heartbeatMsg->Header.Result = HV_RESULT_FAILURE;
        }
        break;

      case HvIcMessageTypeHeartbeat:
        HvKdPrint("Heartbeat sequence %llu", heartbeatMsg->Heartbeat.Sequence);
        heartbeatMsg->Heartbeat.Sequence++;
        break;

      default:
        HvKdPrint("Unknown heartbeat message type %u", heartbeatMsg->Header.Type);
        heartbeatMsg->Header.Result = HV_RESULT_FAILURE;
        break;
    }

    heartbeatMsg->Header.Flags = HV_IC_FLAG_TRANSACTION | HV_IC_FLAG_RESPONSE;
    HvVmbusChannelWritePacket(HeartbeatData->VmbusChannelDeviceObject, VmbusPacketTypeDataInband, FALSE, 0, &heartbeatMsg->Negotiate, heartbeatMsgLength);
  }
}

NTSTATUS
HvpHeartbeatInitialize(
  IN  PDRIVER_OBJECT  DriverObject,
  IN  PUNICODE_STRING RegistryPath,
  IN  PDEVICE_OBJECT  VmbusDeviceObject
  )
{
  PDEVICE_OBJECT      vmbusChannelDeviceObject;
  ULONG               channelId;
  PHV_HEARTBEAT_DATA  heartbeatData;
  NTSTATUS            ntStatus;

  GUID vmbusHeartbeatId = VMBUS_ID_ICHEARTBEAT;

  // Locate heartbeat device object.
  channelId = 0;
  ntStatus = HvVmbusGetNextChannelDeviceObject(
    VmbusDeviceObject,
    vmbusHeartbeatId,
    &channelId,
    &vmbusChannelDeviceObject
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvKdPrint("Failed to get channel VMBus device object (0x%X)", ntStatus);
    return ntStatus;
  }

  // Create heartbeat data.
  heartbeatData = ExAllocatePool(NonPagedPool, sizeof (HV_HEARTBEAT_DATA));
  if (heartbeatData == NULL) {
    return STATUS_INSUFFICIENT_RESOURCES;
  }

  // Create the heartbeat device object.
  ntStatus = IoCreateDevice(
    DriverObject,
    sizeof (HV_HEARTBEAT_DATA),
    NULL,
    FILE_DEVICE_UNKNOWN,
    0,
    FALSE,
    &heartbeatData->DeviceObject
  );
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  heartbeatData->DeviceObject->DeviceExtension = heartbeatData;
  heartbeatData->VmbusDeviceObject        = VmbusDeviceObject;
  heartbeatData->VmbusChannelDeviceObject = vmbusChannelDeviceObject;

  heartbeatData->PacketBufferLength = HV_HEARTBEAT_BUFFER_SIZE;
  heartbeatData->PacketBuffer       = ExAllocatePool(NonPagedPool, heartbeatData->PacketBufferLength);
  if (heartbeatData->PacketBuffer == NULL) {
    return STATUS_INSUFFICIENT_RESOURCES;
  }

  ntStatus = IoAttachDeviceByPointer(
    heartbeatData->DeviceObject,
    vmbusChannelDeviceObject
  );
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  // Register the callback and open the channel.
  ntStatus = HvVmbusChannelRegisterEventCallback(vmbusChannelDeviceObject, (PHVCHANNEL_EVENT_CALLBACK) HvpHeartbeatEventCallback, heartbeatData, NULL);
  if (!NT_SUCCESS(ntStatus)) {
    HvKdPrint("Failed to register channel callback (0x%X)", ntStatus);
    return ntStatus;
  }

  ntStatus = HvVmbusChannelOpen(vmbusChannelDeviceObject, HV_HEARTBEAT_RING_SIZE, HV_HEARTBEAT_RING_SIZE);
  if (!NT_SUCCESS(ntStatus)) {
    HvKdPrint("Failed to open channel (0x%X)", ntStatus);
    return ntStatus;
  }

  return STATUS_SUCCESS;
}
