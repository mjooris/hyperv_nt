//
// hvvmbus.h
// Hyper-V VMBus driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_HVVMBUS_
#define _HV_HVVMBUS_

#include <ntddk.h>

#include "hvdrv.h"
#include "hyperv.h"
#include "vmbus.h"

extern const PHYSICAL_ADDRESS gMaxDmaAddr;

// 20 seconds
#define VMBUS_TIMEOUT       (-(10 * 1000 * 20000))

typedef struct _VMBUS_DATA VMBUS_DATA, *PVMBUS_DATA;

//
// VMBus channel driver state.
//
typedef struct {
  // Parent VMBus data.
  PVMBUS_DATA     VmbusData;
  // Device object for channel.
  PDEVICE_OBJECT  DeviceObject;

  // Channel ID.
  ULONG           ChannelId;
  // Channel type GUID.
  GUID            ChannelType;
  // Channel instance GUID.
  GUID            InstanceId;
  // Channel flags.
  USHORT          Flags;

  // Channel is currently open.
  BOOLEAN         IsOpen;

  // Ring buffer.
  PVOID               RingBuffer;
  // Ring buffer total size.
  ULONG               RingBufferLength;
  // Ring buffer GPADL ID.
  ULONG               RingBufferGpadlId;
  // TX ring buffer pointer.
  PVMBUS_RING_BUFFER  RingTx;
  // TX ring buffer length.
  ULONG               RingTxLength;
  // RX ring buffer pointer.
  PVMBUS_RING_BUFFER  RingRx;
  // RX ring buffer length.
  ULONG               RingRxLength;
} HVVMBUS_CHANNEL_DATA, *PHVVMBUS_CHANNEL_DATA;

//
// VMBus driver state.
//
typedef struct _VMBUS_DATA {
  // Reference to driver object.
  PDRIVER_OBJECT    DriverObject;
  // Reference to VMBus device object.
  PDEVICE_OBJECT    DeviceObject;

  // Hypercall page.
  PVOID             HypercallPage;

  // Interrupt object.
  PKINTERRUPT       InterruptObject;
  // Interrupt vector.
  ULONG             InterruptVector;
  // Interrupt IRQ level.
  KIRQL             InterruptLevel;
  // Interrupt processor affinity.
  KAFFINITY         InterruptAffinity;
  // Interrupt is shareable.
  BOOLEAN           SharableVector;
  // Save floating point state during an interrupt.
  BOOLEAN           SaveFloatState;

  // Incoming SynIC messages buffer.
  PHV_MESSAGE_PAGE        SynIcMessagePage;
  // Incoming SynIC event flags buffer.
  PHV_SYNIC_EVENT_FLAGS   SynIcEventFlags;

  // VMBus event flags.
  PVOID         VmbusEventFlagsPage;
  PVOID         VmbusMonitorPage1;
  PVOID         VmbusMonitorPage2;

  // Message data for VMBus hypercalls.
  PHYPERCALL_POST_MESSAGE_PARAMS  PostMessage;
  // Physical address of VmbusPostMessage.
  PHYSICAL_ADDRESS                PostMessageAddress;

  // DPC invoked when an incoming VMBus management message is received.
  KDPC MessageDpc;

  // Event raised when VmbusMessageTypeRequestChannelsDone is received.
  KEVENT        RequestChannelsEvent;
  // Timeout for RequestChannelsEvent event.
  LARGE_INTEGER RequestChannelsTimeout;

  // VmbusMessageTypeOpenChannelResponse message data from Hyper-V.
  VMBUS_MESSAGE_OPEN_CHANNEL_RESPONSE OpenChannelResponse;
  // Event raised when VmbusMessageTypeOpenChannelResponse is received.
  KEVENT                              OpenChannelResponseEvent;
  // Timeout for OpenChannelResponseEvent event.
  LARGE_INTEGER                       OpenChannelResponseTimeout;

  // VmbusMessageTypeCreateGpadlResponse message data from Hyper-V.
  VMBUS_MESSAGE_CREATE_GPADL_RESPONSE CreateGpadlResponse;
  // Event raised when VmbusMessageTypeCreateGpadlResponse is received.
  KEVENT                              CreateGpadlResponseEvent;
  // Timeout for CreateGpadlResponseEvent event.
  LARGE_INTEGER                       CreateGpadlResponseTimeout;

  // VmbusMessageTypeConnectResponse message data from Hyper-V.
  VMBUS_MESSAGE_CONNECT_RESPONSE ConnectResponse;
  // Event raised when VmbusMessageTypeConnectResponse is received.
  KEVENT                         ConnectResponseEvent;
  // Timeout for ConnectResponseEvent event.
  LARGE_INTEGER                  ConnectResponseTimeout;

  // Connected VMBus version.
  VMBUS_VER VmbusVersion;
  // Current GPADL ID.
  ULONG     CurrentGpadlId;

  PHVVMBUS_CHANNEL_DATA ChannelMap[256];
  // VMBus channel map spinlock.
  KSPIN_LOCK            ChannelMapLock;
} HVVMBUS_DATA, *PHVVMBUS_DATA;

//
// Core functions.
//

NTSTATUS
HvVmbusDispatchCreateClose(
  IN PDEVICE_OBJECT DeviceObject,
  IN PIRP Irp
  );

//
// Hyper-V hypercall functions.
//

NTSTATUS
HvpHypercallInit(
  IN OUT PHVVMBUS_DATA VmbusData
  );

HVSTATUS
HvpHypercallPostMessage(
  IN PHVVMBUS_DATA VmbusData,
  IN PHYSICAL_ADDRESS MessageAddress
  );

HVSTATUS
HvpHypercallSignalEvent(
  IN PHVVMBUS_DATA VmbusData,
  IN PHYSICAL_ADDRESS MonitorParamAddress
  );

//
// SynIC functions.
//

BOOLEAN
HvpIsrSynicInterrupt(
  IN PKINTERRUPT Interrupt,
  IN PHVVMBUS_DATA VmbusData
  );

NTSTATUS
HvpSynicInit(
  IN OUT PHVVMBUS_DATA VmbusData
  );

VOID
HvpSynicCleanup(
  IN OUT PHVVMBUS_DATA VmbusData
  );

//
// Hyper-V util functions.
//

VOID
HvpSetGuestId(
  VOID
  );

//
// Hyper-V VMBus functions.
//

VOID
HvpDpcHandleVmbusMessage(
  IN PKDPC Dpc,
  IN PHVVMBUS_DATA VmbusData,
  IN PVOID SystemArgument1,
  IN PVOID SystemArgument2
  );

ULONG
HvpVmbusGetNextGpadlId(
  IN OUT PHVVMBUS_DATA VmbusData
  );

NTSTATUS
HvpVmbusSendMessage(
  IN PHVVMBUS_DATA    VmbusData,
  IN PVMBUS_MESSAGE VmbusMessage
  );

NTSTATUS
HvpVmbusSendMessageWithSize(
  IN PHVVMBUS_DATA  VmbusData,
  IN PVMBUS_MESSAGE VmbusMessage,
  IN ULONG          VmbusMessageSize
  );

NTSTATUS
HvpVmbusNegotiateConnection(
  IN PHVVMBUS_DATA VmbusData,
  IN VMBUS_VER Version
  );

NTSTATUS
HvpVmbusConnect(
  IN OUT PHVVMBUS_DATA VmbusData
  );

NTSTATUS
HvpVmbusInit(
  IN OUT PHVVMBUS_DATA VmbusData
  );

//
// VMBus channel functions.
//

NTSTATUS
HvpVmbusRequestChannels(
  IN PHVVMBUS_DATA VmbusData
  );

NTSTATUS
HvpDpcVmbusHandleChannelOffer(
  IN     PKDPC Dpc,
  IN OUT PHVVMBUS_DATA VmbusData,
  IN     PVMBUS_MESSAGE_CHANNEL_OFFER ChannelOfferMsg
  );

NTSTATUS
HvpDpcVmbusHandleRescindChannelOffer(
  IN     PKDPC Dpc,
  IN OUT PHVVMBUS_DATA VmbusData,
  IN     PVMBUS_MESSAGE_RESCIND_CHANNEL_OFFER RescindChannelOfferMsg
  );

#endif
