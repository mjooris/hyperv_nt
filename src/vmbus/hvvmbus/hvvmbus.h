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
#include "ntcompat.h"
#include "vmbus.h"

//
// Debug print function.
//
#if DBG
extern ULONG gVmbusDebugLevel;
#define HvDebugPrint(level, fmt, ...) { \
  if (level <= gVmbusDebugLevel) { DbgPrint(__FUNCTION__ "(): " fmt "\n", ##__VA_ARGS__); } \
}
#else
#define HvDebugPrint(level, fmt, ...)
#endif

extern const PHYSICAL_ADDRESS gMaxDmaAddr;

// 20 seconds
#define VMBUS_TIMEOUT       20000

typedef struct _HVVMBUS_DATA HVVMBUS_DATA, *PHVVMBUS_DATA;

//
// VMBus channel allocated GPADL data.
//
typedef struct {
  LIST_ENTRY    ListEntry;

  // GPADL handle ID.
  ULONG Id;

  // Allocated buffer.
  PVOID Buffer;
  // Buffer length.
  ULONG Length;

  // Memory descriptor list (MDL).
  PMDL  Mdl;
} HVCHANNEL_GPADL_DATA, *PHVCHANNEL_GPADL_DATA;

//
// VMBus channel data.
//
typedef struct _HVCHANNEL_DATA {
  // Parent VMBus data.
  PHVVMBUS_DATA   VmbusData;
  // Debug message level.
  ULONG           DebugLevel;
  BOOLEAN         DebugStatsEnable;
  // Debug stats timer.
  KTIMER          DebugStatsTimer;
  // Debug stats DPC.
  KDPC            DebugStatsDpc;

  // Spin lock.
  KSPIN_LOCK              SpinLock;
  // Event DPC.
  KDPC                    EventDpc;
  // Event callback.
  PHVCHANNEL_CALLBACK     Callback;
  // Event callback context.
  PVOID                   CallbackContext;

  // Channel ID.
  ULONG           ChannelId;
  // Channel type GUID.
  HV_GUID         ChannelType;
  // Channel instance GUID.
  HV_GUID         InstanceId;
  // Channel flags.
  USHORT          Flags;
  // Signal ID.
  ULONG           ConnectionSignalId;
  //
  BOOLEAN         HasDedicatedInterrupt;

  // Channel is currently open.
  BOOLEAN         IsOpen;

  LIST_ENTRY      GpadlList;

  // Ring buffer.
  PVOID               RingBuffer;
  // Ring buffer total size.
  ULONG               RingBufferLength;
  // Ring buffer GPADL ID.
  ULONG               RingBufferGpadlId;
  // TX ring buffer pointer.
  PVMBUS_RING_BUFFER  TxRing;
  // TX ring buffer length.
  ULONG               TxRingLength;
  // TX ring spinlock.
  KSPIN_LOCK          TxRingLock;
  // RX ring buffer pointer.
  PVMBUS_RING_BUFFER  RxRing;
  // RX ring buffer length.
  ULONG               RxRingLength;
  // RX ring spinlock.
  KSPIN_LOCK          RxRingLock;

  // VmbusMessageTypeCreateGpadlResponse GPADL ID from Hyper-V.
  ULONG       CreateGpadlResponseGpadlId;
  // VmbusMessageTypeCreateGpadlResponse result from Hyper-V.
  HV_RESULT   CreateGpadlResponseResult;
  // Event raised when VmbusMessageTypeCreateGpadlResponse is received.
  HV_EVENT    CreateGpadlResponseEvent;
  // VmbusMessageTypeOpenChannelResponse open ID from Hyper-V.
  ULONG       OpenResponseOpenId;
  // VmbusMessageTypeOpenChannelResponse result from Hyper-V.
  HV_RESULT   OpenResponseResult;
  // Event raised when VmbusMessageTypeOpenChannelResponse is received.
  HV_EVENT    OpenResponseEvent;
} HVCHANNEL_DATA, *PHVCHANNEL_DATA;

//
// VMBus driver state.
//
typedef struct _HVVMBUS_DATA {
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

  // SynIC Message Page.
  volatile PHV_SYNIC_MESSAGE_PAGE     SynIcMessagePage;
  // SynIC Event Flags Page.
  volatile PHV_SYNIC_EVENT_FLAGS_PAGE SynIcEventFlagsPage;
  BOOLEAN                           UseLegacyEventFlags;

  // VMBus event flags.
  PVOID                 VmbusEventFlagsPage;
  volatile PHV_SYNIC_EVENT_FLAGS VmbusTxEventFlags;
  volatile PHV_SYNIC_EVENT_FLAGS VmbusRxEventFlags;

  PVOID         VmbusMonitorPage1;
  PVOID         VmbusMonitorPage2;

  // Message data for VMBus hypercalls.
  PHYPERCALL_POST_MESSAGE_PARAMS  PostMessage;
  // Physical address of VmbusPostMessage.
  PHYSICAL_ADDRESS                PostMessageAddress;

  // DPC invoked when an incoming VMBus management message is received.
  KDPC MessageDpc;

  // Event raised when VmbusMessageTypeRequestChannelsDone is received.
  HV_EVENT          RequestChannelsEvent;

  // VmbusMessageTypeConnectResponse message data from Hyper-V.
  VMBUS_MESSAGE_CONNECT_RESPONSE ConnectResponse;
  // Event raised when VmbusMessageTypeConnectResponse is received.
  HV_EVENT                       ConnectResponseEvent;

  // Connected VMBus version.
  VMBUS_VERSION VmbusVersion;
  // Current GPADL ID.
  ULONG         CurrentGpadlId;
  KSPIN_LOCK    GpadlIdLock;

  PHVCHANNEL_DATA       ChannelMap[256];
  // VMBus channel map spinlock.
  KSPIN_LOCK            ChannelMapLock;
} HVVMBUS_DATA, *PHVVMBUS_DATA;

//
// Channel debug print function.
//
#if DBG
#define HvChanDebugPrint(channelData, level, fmt, ...) { \
  if (level <= channelData->DebugLevel) { DbgPrint(__FUNCTION__ "(%u): " fmt "\n", channelData->ChannelId, ##__VA_ARGS__); } \
}
#else
#define HvChanDebugPrint(channelData, level, fmt, ...)
#endif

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

HYPERCALLSTATUS
HvpHypercallPostMessage(
  IN PHVVMBUS_DATA VmbusData,
  IN PHYSICAL_ADDRESS MessageAddress
  );

HYPERCALLSTATUS
HvpHypercallSignalEvent(
  IN PHVVMBUS_DATA VmbusData,
  IN ULONG ConnectionId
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

VOID
HvpSynicEom(
  IN PHVVMBUS_DATA VmbusData
  );

//
// Hyper-V util functions.
//

/// @brief Sets the Hyper-V guest ID with current OS information.
VOID
HvpSetGuestId(
  VOID
  );

//
// Hyper-V VMBus functions.
//

/// @brief Returns a pointer to the VMBus driver context.
/// @param DeviceObject A pointer to the VMBus device object.
/// @return A pointer to the VMBus driver context.
PHVVMBUS_DATA
HvpVmbusGetVmbusData(
  IN PDEVICE_OBJECT DeviceObject
  );

/// @brief DPC function handling all pending VMBus management messages.
///        This function runs at IRQL DISPATCH_LEVEL.
/// @param Dpc A pointer to the DPC object used to invoke this routine.
/// @param VmbusData A pointer to the VMBus driver context.
/// @param SystemArgument1 Not used.
/// @param SystemArgument2 Not used.
VOID
HvpVmbusMessageDpc(
  IN PKDPC          Dpc,
  IN PHVVMBUS_DATA  VmbusData,
  IN PVOID          SystemArgument1,
  IN PVOID          SystemArgument2
  );

/// @brief Returns the next available GPADL ID.
/// @param VmbusData A pointer to the VMBus driver context.
/// @return The next available GPADL ID.
ULONG
HvpVmbusGetNextGpadlId(
  IN OUT PHVVMBUS_DATA VmbusData
  );

NTSTATUS
HvpVmbusSendMessage(
  IN PHVVMBUS_DATA  VmbusData,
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
  IN VMBUS_VERSION Version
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
// VMBus channel private functions.
//

/// @brief Returns the number of bytes currently unread in the RX ring buffer.
/// @param ChannelData A pointer to the VMBus channel data.
/// @return The number of bytes currently unread in the RX ring buffer.
inline
ULONG
HviVmbusChannelGetRxAvailable(
  IN PHVCHANNEL_DATA  ChannelData
  )
{
  ULONG readIndex = ChannelData->RxRing->ReadIndex;
  ULONG writeIndex = ChannelData->RxRing->WriteIndex;

  return ChannelData->RxRingLength -
    ((writeIndex >= readIndex)
    ? (ChannelData->RxRingLength - (writeIndex - readIndex))
    : (readIndex - writeIndex));
}

/// @brief Returns the number of bytes remaining in the TX ring buffer.
/// @param ChannelData A pointer to the VMBus channel data.
/// @return The number of bytes remaining in the TX ring buffer.
inline
ULONG
HviVmbusChannelGetTxAvailable(
  IN PHVCHANNEL_DATA  ChannelData
  )
{
  ULONG readIndex = ChannelData->TxRing->ReadIndex;
  ULONG writeIndex = ChannelData->TxRing->WriteIndex;

  return ((writeIndex >= readIndex)
    ? (ChannelData->TxRingLength - (writeIndex - readIndex))
    : (readIndex - writeIndex));
}

VOID
HpvVmbusChannelStartRxIsr(
  IN PHVCHANNEL_DATA  ChannelData
  );

/// @brief DPC subfunction adding a new channel in response to channel offers.
///        This function runs at IRQL DISPATCH_LEVEL.
/// @param Dpc A pointer to the DPC object used to invoke this routine.
/// @param VmbusData A pointer to the VMBus driver context.
/// @param ChannelOfferMsg A pointer to the VMBus channel offer message.
VOID
HvpVmbusChannelOfferDpc(
  IN     PKDPC                        Dpc,
  IN OUT PHVVMBUS_DATA                VmbusData,
  IN     PVMBUS_MESSAGE_CHANNEL_OFFER ChannelOfferMsg
  );

/// @brief DPC subfunction removing a current channel in response to rescinded channel offers.
///        This function runs at IRQL DISPATCH_LEVEL.
/// @param Dpc A pointer to the DPC object used to invoke this routine.
/// @param VmbusData A pointer to the VMBus driver context.
/// @param ChannelOfferMsg A pointer to the VMBus channel rescind offer message.
VOID
HvpVmbusRescindChannelOfferDpc(
  IN     PKDPC                                Dpc,
  IN OUT PHVVMBUS_DATA                        VmbusData,
  IN     PVMBUS_MESSAGE_RESCIND_CHANNEL_OFFER RescindChannelOfferMsg
  );

/// @brief DPC function handling new channel events.
///        This function runs at IRQL DISPATCH_LEVEL.
/// @param Dpc A pointer to the DPC object used to invoke this routine.
/// @param ChannelData A pointer to the VMBus channel driver context.
/// @param SystemArgument1 Not used.
/// @param SystemArgument2 Not used.
VOID
HvpVmbusChannelEventDpc(
  IN PKDPC            Dpc,
  IN PHVCHANNEL_DATA  ChannelData,
  IN PVOID            SystemArgument1,
  IN PVOID            SystemArgument2
  );

VOID
HvpVmbusChannelStatsDpc(
  IN PKDPC            Dpc,
  IN PHVCHANNEL_DATA  ChannelData,
  IN PVOID            SystemArgument1,
  IN PVOID            SystemArgument2
  );

/// @brief Requests all current VMBus channels to be sent.
///        This function must run at IRQL PASSIVE_LEVEL.
/// @param VmbusData A pointer to the VMBus driver data.
/// @return A status code indicating the function result.
NTSTATUS
HvpVmbusRequestChannels(
  IN PHVVMBUS_DATA  VmbusData
  );

/// @brief Signals Hyper-V indicating new data
///        is available in the transmit ring on the specified channel.
/// @param ChannelData A pointer to the VMBus channel data.
VOID
HvpVmbusChannelSignal(
  IN PHVCHANNEL_DATA  ChannelData
  );

/// @brief Reads data from a VMBus channel's receive ring buffer.
/// @param ChannelData A pointer to the VMBus channel data.
/// @param ReadIndex The index into the receive ring buffer to begin reading at.
/// @param ReadLength The number of bytes to advance the read index that is returned.
/// @param Buffer The buffer to read into.
/// @param Length The length of Buffer.
/// @return The new read index into the receive ring buffer.
ULONG
HvpVmbusChannelReadRxRing(
  IN  PHVCHANNEL_DATA ChannelData,
  IN  ULONG           ReadIndex,
  IN  ULONG           ReadLength,
  OUT PVOID           Buffer,
  IN  ULONG           Length
  );

/// @brief Seeks a VMBus channel's receive ring buffer without reading any data.
/// @param ChannelData A pointer to the VMBus channel data.
/// @param ReadIndex The index into the receive ring buffer to begin seeking at.
/// @param ReadLength The number of bytes to advance the read index that is returned.
/// @return The new read index into the receive ring buffer.
inline
ULONG
HviVmbusChannelSeekRxRing(
  IN PHVCHANNEL_DATA  ChannelData,
  IN ULONG            ReadIndex,
  IN ULONG            ReadLength
  )
{
  // Advance the read index, making sure to account for wraparound.
  return (ReadIndex + ReadLength) % ChannelData->RxRingLength;
}

/// @brief Writes data to a VMBus channel's transmit ring buffer.
/// @param ChannelData A pointer to the VMBus channel data.
/// @param WriteIndex The index into the transmit ring buffer to begin writing at.
/// @param Buffer The buffer to write from.
/// @param Length The length of Buffer.
/// @return The new write index into the transmit ring buffer.
ULONG
HvpVmbusChannelWriteTxRing(
  IN PHVCHANNEL_DATA  ChannelData,
  IN ULONG            WriteIndex,
  IN PVOID            Buffer,
  IN ULONG            Length
  );

/// @brief Zeroes data in a VMBus channel's transmit ring buffer.
/// @param ChannelData A pointer to the VMBus channel data.
/// @param WriteIndex The index into the transmit ring buffer to begin zeroing at.
/// @param Length The length to zero.
/// @return The new write index into the transmit ring buffer.
ULONG
HvpVmbusChannelZeroTxRing(
  IN PHVCHANNEL_DATA  ChannelData,
  IN ULONG            WriteIndex,
  IN ULONG            Length
  );

#endif
