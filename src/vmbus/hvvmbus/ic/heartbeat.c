//
// heartbeat.c
// Hyper-V Heartbeat driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "heartbeat.h"
#include "heartbeat_debug.h"

#if DBG
ULONG gHeartbeatDebugLevel = 0;
#endif

static HV_GUID mVmbusHeartbeatId = VMBUS_ID_ICHEARTBEAT;

static VMBUS_VERSION mHvIcHeartbeatVersions[] = {
  HV_HEARTBEAT_VERSION_V3,
  HV_HEARTBEAT_VERSION_V1
};

VOID
HvpHeartbeatChannelCallback(
  IN HV_HANDLE          ChannelHandle,
  IN PHV_HEARTBEAT_DATA HeartbeatData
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
  while (TRUE) {
    //
    // Read the packet.
    //
    pktHeaderLength = sizeof (pktHeader);
    heartbeatMsg = (PHV_IC_MESSAGE_HEARTBEAT) HeartbeatData->PacketBuffer;
    heartbeatMsgLength = HeartbeatData->PacketBufferLength;
    ntStatus = HvVmbusChannelReadPacket(
      ChannelHandle,
      &pktHeader,
      &pktHeaderLength,
      heartbeatMsg,
      &heartbeatMsgLength
    );
    if (ntStatus == STATUS_NOT_FOUND) {
      break;
    } else if (!NT_SUCCESS(ntStatus)) {
      HvDebugPrint(0, "Failed to read packet (0x%X)", ntStatus);
      break;
    }

    HvDebugPrint(2, "Got VMBus packet type %u, length %u, IC type %u", pktHeader.Type, heartbeatMsgLength, heartbeatMsg->Header.Type);
    switch (heartbeatMsg->Header.Type) {
      case HvIcMessageTypeNegotiate:
        ntStatus = HvpIcProcessNegotiateMessage(
          &heartbeatMsg->Negotiate,
          mHvIcHeartbeatVersions,
          ARRSIZE(mHvIcHeartbeatVersions),
          &HeartbeatData->MessageVersion
        );
        if (!NT_SUCCESS(ntStatus)) {
          heartbeatMsg->Header.Result = HV_RESULT_FAILURE;
        }
        break;

      case HvIcMessageTypeHeartbeat:
        HvDebugPrint(2, "Heartbeat sequence %llu", heartbeatMsg->Heartbeat.Sequence);
        heartbeatMsg->Heartbeat.Sequence++;
        break;

      default:
        HvDebugPrint(0, "Unknown heartbeat message type %u", heartbeatMsg->Header.Type);
        heartbeatMsg->Header.Result = HV_RESULT_FAILURE;
        break;
    }

    heartbeatMsg->Header.Flags = HV_IC_FLAG_TRANSACTION | HV_IC_FLAG_RESPONSE;
    ntStatus = HvVmbusChannelWritePacket(
      ChannelHandle,
      VmbusPacketTypeDataInband,
      &heartbeatMsg->Negotiate,
      heartbeatMsgLength,
      FALSE,
      0
    );
  }
}

NTSTATUS
HvpHeartbeatInitialize(
  IN  PDRIVER_OBJECT  DriverObject,
  IN  PUNICODE_STRING RegistryPath,
  IN  PDEVICE_OBJECT  VmbusDeviceObject
  )
{
  HV_HANDLE           channelHandle;
  ULONG               channelId;
  PHV_HEARTBEAT_DATA  heartbeatData;
  NTSTATUS            ntStatus;

#if DBG
  //
  // Get the debug level.
  //
  gHeartbeatDebugLevel = HvGetDebugLevel(RegistryPath, L"HeartbeatDebugLevel");
#endif

  // Locate heartbeat device object.
  channelId = 0;
  ntStatus = HvVmbusGetNextChannel(
    VmbusDeviceObject,
    &mVmbusHeartbeatId,
    &channelId,
    &channelHandle
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvDebugPrint(0, "Failed to get channel VMBus device object (0x%X)", ntStatus);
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

  heartbeatData->DeviceObject->DeviceExtension  = heartbeatData;
  heartbeatData->VmbusDeviceObject              = VmbusDeviceObject;
  heartbeatData->ChannelHandle                  = channelHandle;

  heartbeatData->PacketBufferLength = HV_HEARTBEAT_BUFFER_SIZE;
  heartbeatData->PacketBuffer       = ExAllocatePool(NonPagedPool, heartbeatData->PacketBufferLength);
  if (heartbeatData->PacketBuffer == NULL) {
    return STATUS_INSUFFICIENT_RESOURCES;
  }

  // Open the channel.
  ntStatus = HvVmbusChannelOpen(
    channelHandle,
    HV_HEARTBEAT_RING_SIZE,
    HV_HEARTBEAT_RING_SIZE,
    (PHVCHANNEL_CALLBACK) HvpHeartbeatChannelCallback,
    heartbeatData
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvDebugPrint(0, "Failed to open channel (0x%X)", ntStatus);
    return ntStatus;
  }

  return STATUS_SUCCESS;
}
