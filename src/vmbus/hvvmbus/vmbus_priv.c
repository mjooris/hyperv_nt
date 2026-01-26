//
// vmbus_priv.c
// Hyper-V VMBus driver for Windows NT
//
// VMBus private functions
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvvmbus.h"

VOID HalDisplayString(PSZ text);
int sprintf(char *buffer, const char *format, ...);

typedef struct _NLS_DATA_BLOCK {
    PVOID AnsiCodePageData;
    PVOID OemCodePageData;
    PVOID UnicodeCaseTableData;
} NLS_DATA_BLOCK, *PNLS_DATA_BLOCK;

typedef struct _ARC_DISK_SIGNATURE {
    LIST_ENTRY ListEntry;
    ULONG   Signature;
    PCHAR   ArcName;
    ULONG   CheckSum;
    BOOLEAN ValidPartitionTable;
} ARC_DISK_SIGNATURE, *PARC_DISK_SIGNATURE;

typedef struct _ARC_DISK_INFORMATION {
    LIST_ENTRY DiskSignatures;
} ARC_DISK_INFORMATION, *PARC_DISK_INFORMATION;

typedef enum _CONFIGURATION_CLASS {
    SystemClass,
    ProcessorClass,
    CacheClass,
    AdapterClass,
    ControllerClass,
    PeripheralClass,
    MemoryClass,
    MaximumClass
} CONFIGURATION_CLASS, *PCONFIGURATION_CLASS;

typedef struct _CONFIGURATION_COMPONENT {
    CONFIGURATION_CLASS Class;
    CONFIGURATION_TYPE Type;
    DEVICE_FLAGS Flags;
    USHORT Version;
    USHORT Revision;
    ULONG Key;
    ULONG AffinityMask;
    ULONG ConfigurationDataLength;
    ULONG IdentifierLength;
    PCHAR Identifier;
} CONFIGURATION_COMPONENT, *PCONFIGURATION_COMPONENT;

typedef struct _CONFIGURATION_COMPONENT_DATA {
    struct _CONFIGURATION_COMPONENT_DATA *Parent;
    struct _CONFIGURATION_COMPONENT_DATA *Child;
    struct _CONFIGURATION_COMPONENT_DATA *Sibling;
    CONFIGURATION_COMPONENT ComponentEntry;
    PVOID ConfigurationData;
} CONFIGURATION_COMPONENT_DATA, *PCONFIGURATION_COMPONENT_DATA;

typedef struct _LOADER_PARAMETER_BLOCK {
    LIST_ENTRY LoadOrderListHead;
    LIST_ENTRY MemoryDescriptorListHead;
    LIST_ENTRY BootDriverListHead;
    ULONG KernelStack;
    ULONG Prcb;
    ULONG Process;
    ULONG Thread;
    ULONG RegistryLength;
    PVOID RegistryBase;
    PCONFIGURATION_COMPONENT_DATA ConfigurationRoot;
    PCHAR ArcBootDeviceName;
    PCHAR ArcHalDeviceName;
    PCHAR NtBootPathName;
    PCHAR NtHalPathName;
    PCHAR LoadOptions;
    PNLS_DATA_BLOCK NlsData;
    PARC_DISK_INFORMATION ArcDiskInformation;
    PVOID OemFontFile;
    struct _SETUP_LOADER_BLOCK *SetupLoaderBlock;
    ULONG Spare1;
} LOADER_PARAMETER_BLOCK, *PLOADER_PARAMETER_BLOCK;

extern PLOADER_PARAMETER_BLOCK KeLoaderBlock;

static const VMBUS_VERSION mVmbusVersions[] = {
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

PHVVMBUS_DATA
HvpVmbusGetVmbusData(
  IN PDEVICE_OBJECT DeviceObject
  )
{
  if (DeviceObject->DeviceType != FILE_DEVICE_HVVMBUS) {
    return NULL;
  }
  return (PHVVMBUS_DATA) DeviceObject->DeviceExtension;
}

VOID
HvpVmbusMessageDpc(
  IN PKDPC          Dpc,
  IN PHVVMBUS_DATA  VmbusData,
  IN PVOID          SystemArgument1,
  IN PVOID          SystemArgument2
  )
{
  PHV_MESSAGE     hvMessage;
  PVMBUS_MESSAGE  vmbusMessage;
  ULONG           channelId;

  // Get incoming message for VMBus.
  hvMessage = &VmbusData->SynIcMessagePage->Interrupts[VMBUS_INTERRUPT_MESSAGE];
  if ((hvMessage->MessageType != HvMessageTypeChannel) || (hvMessage->PayloadSize < sizeof (vmbusMessage->Header))) {
    HvDbgPrint("Received invalid Hyper-V message type %u: %u bytes", hvMessage->MessageType, hvMessage->PayloadSize);
    HvpSynicEom(VmbusData);
    return;
  }

  vmbusMessage = (PVMBUS_MESSAGE) hvMessage->Data;
  if ((vmbusMessage->Header.MessageType > VmbusMessageTypeMax) || (hvMessage->PayloadSize < mVmbusMessageSizes[vmbusMessage->Header.MessageType])) {
    HvDbgPrint("Received invalid VMBus message size %u bytes for type %u, should be %u bytes",
      hvMessage->PayloadSize, vmbusMessage->Header.MessageType,
      mVmbusMessageSizes[vmbusMessage->Header.MessageType]
    );
    HvpSynicEom(VmbusData);
    return;
  }

  HvDbgPrint("Received new VMBus message type %u, length: %u bytes", vmbusMessage->Header.MessageType, hvMessage->PayloadSize);
  switch (vmbusMessage->Header.MessageType) {
    case VmbusMessageTypeChannelOffer:
      HvpVmbusChannelOfferDpc(Dpc, VmbusData, &vmbusMessage->ChannelOffer);
      break;

    case VmbusMessageTypeRescindChannelOffer:
      HvpVmbusRescindChannelOfferDpc(Dpc, VmbusData, &vmbusMessage->RescindChannelOffer);
      break;

    case VmbusMessageTypeOpenChannelResponse:
      channelId = vmbusMessage->OpenChannelResponse.ChannelId;
      if (VmbusData->ChannelMap[channelId] != NULL) {
        VmbusData->ChannelMap[channelId]->OpenResponseOpenId = vmbusMessage->OpenChannelResponse.OpenId;
        VmbusData->ChannelMap[channelId]->OpenResponseResult = vmbusMessage->OpenChannelResponse.Result;
        HvSetEvent(&VmbusData->ChannelMap[channelId]->OpenResponseEvent);
      }
      break;

    case VmbusMessageTypeCreateGpadlResponse:
      channelId = vmbusMessage->CreateGpadlResponse.ChannelId;
      if (VmbusData->ChannelMap[channelId] != NULL) {
        VmbusData->ChannelMap[channelId]->CreateGpadlResponseGpadlId  = vmbusMessage->CreateGpadlResponse.GpadlId;
        VmbusData->ChannelMap[channelId]->CreateGpadlResponseResult   = vmbusMessage->CreateGpadlResponse.Result;
        HvSetEvent(&VmbusData->ChannelMap[channelId]->CreateGpadlResponseEvent);
      }
      break;

    case VmbusMessageTypeRequestChannelsDone:
      HvSetEvent(&VmbusData->RequestChannelsEvent);
      break;

    case VmbusMessageTypeConnectResponse:
      RtlCopyMemory(&VmbusData->ConnectResponse, vmbusMessage, sizeof (VmbusData->ConnectResponse));
      HvSetEvent(&VmbusData->ConnectResponseEvent);
      break;

    default:
      HvDbgPrint("Received unexpected VMBus message type %u", vmbusMessage->Header.MessageType);
      break;
  }

  HvpSynicEom(VmbusData);
}

ULONG
HvpVmbusGetNextGpadlId(
  IN OUT PHVVMBUS_DATA VmbusData
  )
{
  do {
    // Get next ID. TODO: Possible that this does eventually wraparound.
    InterlockedIncrement(&VmbusData->CurrentGpadlId);
  } while (VmbusData->CurrentGpadlId == VMBUS_GPADL_NULL);

  return VmbusData->CurrentGpadlId;
}

NTSTATUS
HvpVmbusSendMessage(
  IN PHVVMBUS_DATA  VmbusData,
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
  BOOLEAN         hypercallCompleted;
  HYPERCALLSTATUS hypercallStatus;
  NTSTATUS        ntStatus;

  VmbusData->PostMessage->ConnectionId = 1; // TODO can be dynamic
  VmbusData->PostMessage->MessageType  = HypercallMessageTypeChannel;
  VmbusData->PostMessage->PayloadSize  = VmbusMessageSize;
  RtlCopyMemory(VmbusData->PostMessage->Message, VmbusMessage, VmbusMessageSize);

  //HvDbgPrint("Post to conn 0x%X, type 0x%X, %u bytes", VmbusData->PostMessage->ConnectionId,
  //  VmbusData->PostMessage->MessageType, VmbusData->PostMessage->PayloadSize);

  // Multiple hypercalls may fail due to lack of resources on the host
  //   side, just try again if that happens.
  hypercallCompleted = FALSE;
  for (int i = 0; i < HYPERCALL_RETRY_COUNT; i++) {
    hypercallStatus = HvpHypercallPostMessage(VmbusData, VmbusData->PostMessageAddress);
    switch (hypercallStatus) {
      case HYPERCALL_STATUS_SUCCESS:
        ntStatus = STATUS_SUCCESS;
        hypercallCompleted = TRUE;
        break;

      case HYPERCALL_STATUS_INSUFFICIENT_MEMORY:
      case HYPERCALL_STATUS_INSUFFICIENT_BUFFERS:
        ntStatus = STATUS_INSUFFICIENT_RESOURCES;
        break;

      default:
        ntStatus = STATUS_IO_DEVICE_ERROR;
        hypercallCompleted = TRUE;
        break;
    }

    if (hypercallCompleted) {
      break;
    }
    KeStallExecutionProcessor(10);
  }

  if (!NT_SUCCESS(ntStatus)) {
    HvDbgPrint("Post of VMBus message type %u failed with hypercall status: 0x%X",
      VmbusMessage->Header.MessageType, hypercallStatus);
  }

  return ntStatus;
}

NTSTATUS
HvpVmbusNegotiateConnection(
  IN PHVVMBUS_DATA VmbusData,
  IN VMBUS_VERSION Version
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
  HvResetEvent(&VmbusData->ConnectResponseEvent);
  ntStatus = HvpVmbusSendMessage(VmbusData, (PVMBUS_MESSAGE) &connectMsg);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  // Wait for VMBus connection response.
  if (!HvWaitEvent(&VmbusData->ConnectResponseEvent, VMBUS_TIMEOUT)) {
    return STATUS_TIMEOUT;
  }

  return (VmbusData->ConnectResponse.Supported) ? STATUS_SUCCESS : STATUS_NOT_SUPPORTED;
}

NTSTATUS
HvpVmbusConnect(
  IN OUT PHVVMBUS_DATA VmbusData
  )
{
  VMBUS_VERSION  vmbusVersion2008   = VMBUS_VERSION_WS2008;
  VMBUS_VERSION  vmbusVersion2008R2 = VMBUS_VERSION_WS2008R2;
  NTSTATUS       ntStatus;

  for (int i = 0; i < ARRAYSIZE(mVmbusVersions); i++) {
    HvDbgPrint("Attempting connection with VMBus version %u.%u", mVmbusVersions[i].Major, mVmbusVersions[i].Minor);
    ntStatus = HvpVmbusNegotiateConnection(VmbusData, mVmbusVersions[i]);
    if (NT_SUCCESS(ntStatus)) {
      VmbusData->VmbusVersion = mVmbusVersions[i];

      VmbusData->UseLegacyEventFlags = (
        ((VmbusData->VmbusVersion.Major == vmbusVersion2008.Major) && (VmbusData->VmbusVersion.Minor == vmbusVersion2008.Minor)) || 
        ((VmbusData->VmbusVersion.Major == vmbusVersion2008R2.Major) && (VmbusData->VmbusVersion.Minor == vmbusVersion2008R2.Minor))
      );
      HvDbgPrint("Connected to VMBus version %u.%u", VmbusData->VmbusVersion.Major, VmbusData->VmbusVersion.Minor);
      break;
    }

    HvDbgPrint("Failed connection with status 0x%X", ntStatus);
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
  HvDbgPrint("VMBus post message data located at %p, physical: 0x%X", VmbusData->PostMessage, VmbusData->PostMessageAddress);

  VmbusData->VmbusEventFlagsPage = MmAllocateContiguousMemory(PAGE_SIZE, gMaxDmaAddr);
  VmbusData->VmbusMonitorPage1 = MmAllocateContiguousMemory(PAGE_SIZE, gMaxDmaAddr);
  VmbusData->VmbusMonitorPage2 = MmAllocateContiguousMemory(PAGE_SIZE, gMaxDmaAddr);

  VmbusData->VmbusRxEventFlags = (PHV_SYNIC_EVENT_FLAGS) VmbusData->VmbusEventFlagsPage;
  VmbusData->VmbusTxEventFlags = (PHV_SYNIC_EVENT_FLAGS) (((PUCHAR) VmbusData->VmbusEventFlagsPage) + (PAGE_SIZE / 2));

  VmbusData->CurrentGpadlId = VMBUS_GPADL_NULL;

  // Setup locks.
  KeInitializeSpinLock(&VmbusData->ChannelMapLock);

  // Setup DPCs.
  KeInitializeDpc(&VmbusData->MessageDpc, (PKDEFERRED_ROUTINE) HvpVmbusMessageDpc, VmbusData);

  // Setup various events for synchronous VMBus activities.
  HvInitializeEvent(&VmbusData->RequestChannelsEvent);
  HvInitializeEvent(&VmbusData->ConnectResponseEvent);

  // Clear all channel data.
  RtlZeroMemory(VmbusData->ChannelMap, sizeof (VmbusData->ChannelMap));

  // Initialize the SynIC and enable interrupts.
  ntStatus = HvpSynicInit(VmbusData);
  if (!NT_SUCCESS(ntStatus)) {
    HvDbgPrint("Failed to init SynIC (0x%X)", ntStatus);
    return ntStatus;
  }

  // Establish a connection to the VMBus.
  ntStatus = HvpVmbusConnect(VmbusData);
  if (!NT_SUCCESS(ntStatus)) {
    HvDbgPrint("Failed to connect to the VMBus (0x%X)", ntStatus);
    return ntStatus;
  }

  // Request all current channels.
  ntStatus = HvpVmbusRequestChannels(VmbusData);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  return STATUS_SUCCESS;
}
