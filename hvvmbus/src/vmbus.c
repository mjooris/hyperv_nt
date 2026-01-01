//
// vmbus.c
// Hyper-V VMBus driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvvmbus.h"

static const VMBUS_VER mVmbusVersions[] = {
  VMBUS_VERSION_WS2008R2,
  VMBUS_VERSION_WS2008
};

static const ULONG mVmbusMessageSizes[VmbusMessageTypeMax] = {
  0, // VmbusMessageTypeInvalid
  sizeof (VMBUS_MESSAGE_CHANNEL_OFFER), // VmbusMessageTypeChannelOffer
  sizeof (VMBUS_MESSAGE_RESCIND_CHANNEL_OFFER), // VmbusMessageTypeRescindChannelOffer
  sizeof (VMBUS_MESSAGE_REQUEST_CHANNELS), // VmbusMessageTypeRequestChannels
  sizeof (VMBUS_MESSAGE_REQUEST_CHANNELS_DONE), // VmbusMessageTypeRequestChannelsDone
  sizeof (VMBUS_MESSAGE_OPEN_CHANNEL), // VmbusMessageTypeOpenChannel
  sizeof (VMBUS_MESSAGE_OPEN_CHANNEL_RESPONSE), // VmbusMessageTypeOpenChannelResponse
  sizeof (VMBUS_MESSAGE_CLOSE_CHANNEL), // VmbusMessageTypeCloseChannel
  0, // VmbusMessageTypeGpadlHeader
  0, // VmbusMessageTypeGpadlBody
  sizeof (VMBUS_MESSAGE_CREATE_GPADL_RESPONSE), // VmbusMessageTypeGpadlCreated
  0, // VmbusMessageTypeGpadlTeardown
  0, // VmbusMessageTypeGpadlTeardownResponse
  sizeof (VMBUS_MESSAGE_FREE_CHANNEL), // VmbusMessageTypeFreeChannel
  sizeof (VMBUS_MESSAGE_CONNECT), // VmbusMessageTypeConnect
  sizeof (VMBUS_MESSAGE_CONNECT_RESPONSE), // VmbusMessageTypeConnectResponse
  sizeof (VMBUS_MESSAGE_DISCONNECT), // VmbusMessageTypeDisconnect
  0, // VmbusMessageTypeDisconnectResponse
  0, // VmbusMessageTypeModifyChannel
  0, // VmbusMessageTypeModifyChannelResponse
};

/// @brief DPC that handles pending VMBus management messages.
/// @param Dpc A pointer to the DPC object used to invoke this routine.
/// @param VmbusData A pointer to the VMBus driver context.
/// @param SystemArgument1 Not used.
/// @param SystemArgument2 Not used.
VOID
HvpDpcHandleVmbusMessage(
  IN PKDPC Dpc,
  IN PHVVMBUS_DATA VmbusData,
  IN PVOID SystemArgument1,
  IN PVOID SystemArgument2
  )
{
  PHV_MESSAGE     hvMessage;
  PVMBUS_MESSAGE  vmbusMessage;

  // Get incoming message for VMBus.
  hvMessage = &VmbusData->SynIcMessagePage->MessageSlots[VMBUS_INTERRUPT_MESSAGE];
  if ((hvMessage->MessageType != HvMessageTypeChannel) || (hvMessage->PayloadSize < sizeof (vmbusMessage->Header))) {
    HvKdPrint("Received invalid Hyper-V message type %u: %u bytes", hvMessage->MessageType, hvMessage->PayloadSize);
    HvpSynicEom(VmbusData);
    return;
  }

  vmbusMessage = (PVMBUS_MESSAGE) hvMessage->Data;
  if ((vmbusMessage->Header.MessageType > VmbusMessageTypeMax) || (hvMessage->PayloadSize < mVmbusMessageSizes[vmbusMessage->Header.MessageType])) {
    HvKdPrint("Received invalid VMBus message size %u bytes for type %u, should be %u bytes",
      hvMessage->PayloadSize, vmbusMessage->Header.MessageType,
      mVmbusMessageSizes[vmbusMessage->Header.MessageType]
    );
    HvpSynicEom(VmbusData);
    return;
  }

  HvKdPrint("Received new VMBus message type %u, length: %u bytes", vmbusMessage->Header.MessageType, hvMessage->PayloadSize);
  switch (vmbusMessage->Header.MessageType) {
    case VmbusMessageTypeChannelOffer:
      HvpDpcVmbusHandleChannelOffer(Dpc, VmbusData, &vmbusMessage->ChannelOffer);
      break;

    case VmbusMessageTypeRescindChannelOffer:
      HvpDpcVmbusHandleRescindChannelOffer(Dpc, VmbusData, &vmbusMessage->RescindChannelOffer);
      break;

    case VmbusMessageTypeOpenChannelResponse:
      RtlCopyMemory(&VmbusData->OpenChannelResponse, vmbusMessage, sizeof (VmbusData->OpenChannelResponse));
      KeSetEvent(&VmbusData->OpenChannelResponseEvent, (KPRIORITY) 0, FALSE);
      break;

    case VmbusMessageTypeCreateGpadlResponse:
      RtlCopyMemory(&VmbusData->CreateGpadlResponse, vmbusMessage, sizeof (VmbusData->CreateGpadlResponse));
      KeSetEvent(&VmbusData->CreateGpadlResponseEvent, (KPRIORITY) 0, FALSE);
      break;

    case VmbusMessageTypeRequestChannelsDone:
      KeSetEvent(&VmbusData->RequestChannelsEvent, (KPRIORITY) 0, FALSE);
      break;

    case VmbusMessageTypeConnectResponse:
      RtlCopyMemory(&VmbusData->ConnectResponse, vmbusMessage, sizeof (VmbusData->ConnectResponse));
      KeSetEvent(&VmbusData->ConnectResponseEvent, (KPRIORITY) 0, FALSE);
      break;

    default:
      HvKdPrint("Received unexpected VMBus message type %u", vmbusMessage->Header.MessageType);
      break;
  }

  HvpSynicEom(VmbusData);
}

ULONG
HvpVmbusGetNextGpadlId(
  IN OUT PHVVMBUS_DATA VmbusData
  )
{
  ULONG gpadlId;

  do {
    gpadlId = (ULONG) InterlockedIncrement((PLONG) &VmbusData->CurrentGpadlId);
  } while (gpadlId == VMBUS_GPADL_NULL);

  return gpadlId;
}

NTSTATUS
HvpVmbusSendMessage(
  IN PHVVMBUS_DATA    VmbusData,
  IN PVMBUS_MESSAGE VmbusMessage
  )
{
  if (VmbusMessage->Header.MessageType >= VmbusMessageTypeMax) {
    return STATUS_INVALID_PARAMETER;
  }
  return HvpVmbusSendMessageWithSize(VmbusData, VmbusMessage, mVmbusMessageSizes[VmbusMessage->Header.MessageType]);
}

NTSTATUS
HvpVmbusSendMessageWithSize(
  IN PHVVMBUS_DATA  VmbusData,
  IN PVMBUS_MESSAGE VmbusMessage,
  IN ULONG          VmbusMessageSize
  )
{
  BOOLEAN   hvCompleted;
  HVSTATUS  hvStatus;
  NTSTATUS  ntStatus;

  VmbusData->PostMessage->ConnectionId = 1; // TODO can be dynamic
  VmbusData->PostMessage->MessageType  = HypercallMessageTypeChannel;
  VmbusData->PostMessage->PayloadSize  = VmbusMessageSize;
  RtlCopyMemory(VmbusData->PostMessage->Message, VmbusMessage, VmbusMessageSize);

  HvKdPrint("Post to conn 0x%X, type 0x%X, %u bytes", VmbusData->PostMessage->ConnectionId,
    VmbusData->PostMessage->MessageType, VmbusData->PostMessage->PayloadSize);

  // Multiple hypercalls may fail due to lack of resources on the host
  //   side, just try again if that happens.
  hvCompleted = FALSE;
  for (int i = 0; i < HYPERCALL_RETRY_COUNT; i++) {
    hvStatus = HvpHypercallPostMessage(VmbusData, VmbusData->PostMessageAddress);
    switch (hvStatus) {
      case HV_STATUS_SUCCESS:
        ntStatus = STATUS_SUCCESS;
        hvCompleted = TRUE;
        break;

      case HV_STATUS_INSUFFICIENT_MEMORY:
      case HV_STATUS_INSUFFICIENT_BUFFERS:
        ntStatus = STATUS_INSUFFICIENT_RESOURCES;
        break;

      default:
        ntStatus = STATUS_IO_DEVICE_ERROR;
        hvCompleted = TRUE;
        break;
    }

    if (hvCompleted) {
      break;
    }
    KeStallExecutionProcessor(10);
  }

  if (!NT_SUCCESS(ntStatus)) {
    HvKdPrint("Post of VMBus message type %u failed with HV status: 0x%X",
      VmbusMessage->Header.MessageType, hvStatus);
  }

  return ntStatus;
}

NTSTATUS
HvpVmbusNegotiateConnection(
  IN PHVVMBUS_DATA VmbusData,
  IN VMBUS_VER Version
  )
{
  VMBUS_MESSAGE_CONNECT connectMsg;
  NTSTATUS              ntStatus;

  connectMsg.Header.MessageType = VmbusMessageTypeConnect;
  connectMsg.TargetProcessor    = 0;
  connectMsg.ProtocolVersion    = Version;
  connectMsg.EventFlagsAddress  = MmGetPhysicalAddress(VmbusData->VmbusEventFlagsPage);
  connectMsg.Monitor1Address    = MmGetPhysicalAddress(VmbusData->VmbusMonitorPage1);
  connectMsg.Monitor2Address    = MmGetPhysicalAddress(VmbusData->VmbusMonitorPage2);

  // Send connection request to VMBus.
  ntStatus = HvpVmbusSendMessage(VmbusData, (PVMBUS_MESSAGE) &connectMsg);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  // Wait for VMBus connection response.
  ntStatus = KeWaitForSingleObject(
    &VmbusData->ConnectResponseEvent,
    Executive,
    KernelMode,
    FALSE,
    &VmbusData->ConnectResponseTimeout
  );
  if (ntStatus == STATUS_TIMEOUT) {
    return ntStatus;
  }

  return (VmbusData->ConnectResponse.Supported) ? STATUS_SUCCESS : STATUS_NOT_SUPPORTED;
}

NTSTATUS
HvpVmbusConnect(
  IN OUT PHVVMBUS_DATA VmbusData
  )
{
  NTSTATUS ntStatus;

  for (int i = 0; i < ARRAYSIZE(mVmbusVersions); i++) {
    HvKdPrint("Attempting connection with VMBus version 0x%X", mVmbusVersions[i]);
    ntStatus = HvpVmbusNegotiateConnection(VmbusData, mVmbusVersions[i]);
    if (NT_SUCCESS(ntStatus)) {
      VmbusData->VmbusVersion = mVmbusVersions[i];
      HvKdPrint("Connected to VMBus version 0x%X", VmbusData->VmbusVersion);
      break;
    }

    HvKdPrint("Failed connection with status 0x%X", ntStatus);
    if (ntStatus != STATUS_NOT_SUPPORTED) {
      break;
    }
  }

  return ntStatus;
}

NTSTATUS
HvpVmbusInit(
  IN OUT PHVVMBUS_DATA VmbusData
  )
{
  NTSTATUS ntStatus;

  // Allocate data for post message hypercall.
  VmbusData->PostMessage = MmAllocateContiguousMemory(sizeof (HYPERCALL_POST_MESSAGE_PARAMS), gMaxDmaAddr);
  if (VmbusData->PostMessage == NULL) {
    return STATUS_INSUFFICIENT_RESOURCES;
  }
  VmbusData->PostMessageAddress = MmGetPhysicalAddress(VmbusData->PostMessage);
  HvKdPrint("VMBus post message data located at %p, physical: 0x%X", VmbusData->PostMessage, VmbusData->PostMessageAddress);

  VmbusData->VmbusEventFlagsPage = MmAllocateContiguousMemory(PAGE_SIZE, gMaxDmaAddr);
  VmbusData->VmbusMonitorPage1 = MmAllocateContiguousMemory(PAGE_SIZE, gMaxDmaAddr);
  VmbusData->VmbusMonitorPage2 = MmAllocateContiguousMemory(PAGE_SIZE, gMaxDmaAddr);

  VmbusData->CurrentGpadlId = VMBUS_GPADL_NULL;

  // Setup locks.
  KeInitializeSpinLock(&VmbusData->ChannelMapLock);

  // Setup DPCs.
  KeInitializeDpc(&VmbusData->MessageDpc, (PKDEFERRED_ROUTINE) HvpDpcHandleVmbusMessage, VmbusData);

  // Setup various events for synchronous VMBus activities.
  VmbusData->RequestChannelsTimeout.QuadPart = VMBUS_TIMEOUT;
  VmbusData->OpenChannelResponseTimeout.QuadPart = VMBUS_TIMEOUT;
  VmbusData->CreateGpadlResponseTimeout.QuadPart = VMBUS_TIMEOUT;
  VmbusData->ConnectResponseTimeout.QuadPart = VMBUS_TIMEOUT;

  KeInitializeEvent(&VmbusData->RequestChannelsEvent, SynchronizationEvent, FALSE);
  KeInitializeEvent(&VmbusData->OpenChannelResponseEvent, SynchronizationEvent, FALSE);
  KeInitializeEvent(&VmbusData->CreateGpadlResponseEvent, SynchronizationEvent, FALSE);
  KeInitializeEvent(&VmbusData->ConnectResponseEvent, SynchronizationEvent, FALSE);

  // Initialize the SynIC and enable interrupts.
  ntStatus = HvpSynicInit(VmbusData);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  // Establish a connection to the VMBus.
  ntStatus = HvpVmbusConnect(VmbusData);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  // Request all current channels.
  ntStatus = HvpVmbusRequestChannels(VmbusData);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  return STATUS_SUCCESS;
}
