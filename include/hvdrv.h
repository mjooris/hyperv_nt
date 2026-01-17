//
// hvdrv.h
// Hyper-V shared driver definitions
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_DRV_
#define _HV_DRV_

#include "vmbus.h"

#define BIT0  (1<<0)
#define BIT1  (1<<1)
#define BIT2  (1<<2)
#define BIT3  (1<<3)
#define BIT4  (1<<4)
#define BIT5  (1<<5)
#define BIT6  (1<<6)
#define BIT7  (1<<7)
#define BIT8  (1<<8)
#define BIT9  (1<<9)
#define BIT10 (1<<10)
#define BIT11 (1<<11)
#define BIT12 (1<<12)
#define BIT13 (1<<13)
#define BIT14 (1<<14)
#define BIT15 (1<<15)
#define BIT16 (1<<16)
#define BIT17 (1<<17)
#define BIT18 (1<<18)
#define BIT19 (1<<19)
#define BIT20 (1<<20)
#define BIT21 (1<<21)
#define BIT22 (1<<22)
#define BIT23 (1<<23)
#define BIT24 (1<<24)
#define BIT25 (1<<25)
#define BIT26 (1<<26)
#define BIT27 (1<<27)
#define BIT28 (1<<28)
#define BIT29 (1<<29)
#define BIT30 (1<<30)
#define BIT31 (1<<31)

#define BITRange(start, end) (                \
  ((((ULONG) 0xFFFFFFFF) << (31 - (end))) >> \
  ((31 - (end)) + (start))) <<                \
  (start)                                     \
)
#define BITRange64(start, end) (                \
  ((((ULONGLONG) 0xFFFFFFFFFFFFFFFF) << (63 - (end))) >> \
  ((63 - (end)) + (start))) <<                \
  (start)                                     \
)

#define ARRAYSIZE(x)      (sizeof (x) / sizeof (*(x)))

#if DBG
#define HvDbgPrint(fmt, ...) { DbgPrint(__FUNCTION__ "(): " fmt "\n", ##__VA_ARGS__); }
#else
#define HvDbgPrint(fmt, ...)
#endif

#define BitTest _bittest
#define BitTestAndComplement _bittestandcomplement
#define BitTestAndSet _bittestandset
#define BitTestAndReset _bittestandreset
#define InterlockedBitTestAndSet _interlockedbittestandset
#define InterlockedBitTestAndSetAcquire _interlockedbittestandset
#define InterlockedBitTestAndSetRelease _interlockedbittestandset
#define InterlockedBitTestAndSetNoFence _interlockedbittestandset
#define InterlockedBitTestAndReset _interlockedbittestandreset
#define InterlockedBitTestAndResetAcquire _interlockedbittestandreset
#define InterlockedBitTestAndResetRelease _interlockedbittestandreset
#define InterlockedBitTestAndResetNoFence _interlockedbittestandreset

_Must_inspect_result_
BOOLEAN
_bittest (
    _In_reads_bytes_((Offset/8)+1) LONG const *Base,
    _In_range_(>=,0) LONG Offset
    );

BOOLEAN
_bittestandcomplement (
    _Inout_updates_bytes_((Offset/8)+1) LONG *Base,
    _In_range_(>=,0) LONG Offset
    );

BOOLEAN
_bittestandset (
    _Inout_updates_bytes_((Offset/8)+1) LONG *Base,
    _In_range_(>=,0) LONG Offset
    );

BOOLEAN
_bittestandreset (
    _Inout_updates_bytes_((Offset/8)+1) LONG *Base,
    _In_range_(>=,0) LONG Offset
    );

BOOLEAN
_interlockedbittestandset (
    _Inout_updates_bytes_((Offset/8)+1) _Interlocked_operand_ LONG volatile *Base,
    _In_range_(>=,0) LONG Offset
    );

BOOLEAN
_interlockedbittestandreset (
    _Inout_updates_bytes_((Offset/8)+1) _Interlocked_operand_ LONG volatile *Base,
    _In_range_(>=,0) LONG Offset
    );

#ifdef HVVMBUS_EXPORT_API
#define HYPERV_API __declspec(dllexport)
#else
#define HYPERV_API __declspec(dllimport)
#endif

#define HV_VMBUS_ROOT_PATH        L"\\Device\\hvvmbus"
#define FILE_DEVICE_HVVMBUS       0x00009F64

//
// VMBus channel data.
//
typedef struct _HVCHANNEL_DATA HVCHANNEL_DATA, *PHVCHANNEL_DATA;

//
// VMBus channel event callback.
//
typedef void (*PHVCHANNEL_CALLBACK)(PHVCHANNEL_DATA ChannelData, PVOID Context);

//
// VMBus channel debug levels.
//
#define HVCHANNEL_DEBUG_MGMT      BIT0
#define HVCHANNEL_DEBUG_GPADL     BIT1
#define HVCHANNEL_DEBUG_MSG       BIT2
#define HVCHANNEL_DEBUG_MSG_WRAP  BIT3

//
// Hyper-V event wrapper.
//
typedef struct {
  KEVENT Event;	
} HV_EVENT, *PHV_EVENT;

//
// Hyper-V util functions.
//

/// @brief Checks the current platform for Hyper-V presence.
/// @return STATUS_SUCCESS if the current platform is Hyper-V.
HYPERV_API
NTSTATUS
HvDetectHyperV(
  VOID
  );

HYPERV_API
VOID
HvGetHyperVFeatures(
  VOID
  );

/// @brief Allocates a nonpaged buffer and optionally an MDL.
/// @param Length The length of the buffer to allocate.
/// @param Buffer A pointer to place the pointer to the buffer.
/// @param Mdl An optional pointer to place the pointer to the MDL.
/// @return STATUS_SUCCESS if the buffer was allocated.
HYPERV_API
NTSTATUS
HvAllocateBuffer(
  IN  ULONG     Length,
  OUT PVOID     *Buffer,
  OUT PMDL      *Mdl OPTIONAL
  );

/// @brief Frees a buffer and optionally a MDL if one was allocated intially.
/// @param Buffer A pointer to the buffer to free.
/// @param Mdl A pointer to the MDL to free.
HYPERV_API
VOID
HvFreeBuffer(
  IN PVOID    Buffer,
  IN PMDL     Mdl OPTIONAL
  );

/// @brief Sets up an event object to be used as a synchronization mechanism.
/// @param Event A pointer to the event object.
HYPERV_API
VOID
HvInitializeEvent(
  IN PHV_EVENT  Event
  );

/// @brief Clears the Signaled state of the specified event.
/// @param Event A pointer to the event object.
HYPERV_API
VOID
HvResetEvent(
  IN PHV_EVENT  Event
  );

/// @brief Sets the Signaled state of the specified event.
/// @param Event A pointer to the event object.
HYPERV_API
VOID
HvSetEvent(
  IN PHV_EVENT  Event
  );

/// @brief Waits for the specified event to be set to the Signaled state, or the wait times out.
/// @param Event A pointer to the event object.
/// @param MsToWait The number of milliseconds to wait for the event to enter the Signaled state, or 0 to wait indefinitely.
/// @return TRUE if the event was signaled prior to the timeout expiring.
/// @remarks This function must only be called from IRQL PASSIVE_LEVEL.
HYPERV_API
BOOLEAN
HvWaitEvent(
  IN PHV_EVENT  Event,
  IN ULONG      MsToWait
  );

//
// VMBus functions.
//

/// @brief Gets the VMBus device object.
/// @param DeviceObject A pointer to place the device object pointer.
/// @return A status code indicating the function result.
HYPERV_API
NTSTATUS
HvVmbusGetDeviceObject(
  OUT PDEVICE_OBJECT *VmbusDeviceObject
  );

/// @brief Gets the VMBus channel data for the channel that matches the requested type.
/// @param VmbusDeviceObject A pointer to the VMBus device object.
/// @param ChannelType The channel type GUID to search for.
/// @param ChannelId A pointer to the current channel ID.
/// @param ChannelData A pointer to place the channel data pointer.
/// @return A status code indicating the function result.
HYPERV_API
NTSTATUS
HvVmbusGetNextChannelData(
  IN     PDEVICE_OBJECT   VmbusDeviceObject,
  IN     GUID             ChannelType,
  IN OUT PULONG           ChannelId,
     OUT PHVCHANNEL_DATA  *ChannelData
  );

HYPERV_API
VOID
HvVmbusChannelSetDebug(
  IN OUT PHVCHANNEL_DATA  ChannelData,
  IN     ULONG            DebugLevel
  );

HYPERV_API
NTSTATUS
HvVmbusChannelOpen(
  IN OUT PHVCHANNEL_DATA      ChannelData,
  IN     ULONG                TxRingLength,
  IN     ULONG                RxRingLength,
  IN     PHVCHANNEL_CALLBACK  Callback OPTIONAL,
  IN     PVOID                CallbackContext OPTIONAL
  );

/// @brief Creates and configures a GPADL buffer for a VMBus channel.
/// @param ChannelData A pointer to the VMBus channel data.
/// @param Length The desired length of the buffer.
/// @param Buffer A pointer to place the buffer pointer into.
/// @param GpadlId A pointer to place the GPADL ID into.
/// @return A status code indicating the function result.
HYPERV_API
NTSTATUS
HvVmbusChannelCreateGpadl(
  IN OUT PHVCHANNEL_DATA  ChannelData,
  IN     ULONG            Length,
     OUT PVOID            *Buffer,
     OUT PULONG           GpadlId
  );

/// @brief 
/// @param ChannelData 
/// @param Buffer 
/// @param Length 
/// @return 
HYPERV_API
NTSTATUS
HvVmbusChannelPeekPacket(
  IN     PHVCHANNEL_DATA  ChannelData,
  IN OUT PVOID            Buffer,
  IN     ULONG            Length
  );

/// @brief Reads the next available packet from a VMBus channel's receive buffer.
/// @param ChannelData A pointer to the VMBus channel data.
/// @param Header A pointer representing a buffer to read the packet header into. This parameter is optional and can be NULL.
/// @param HeaderLength A pointer representing the length of Header. If HeaderLength is larger than the actual header length,
///                     the actual header length is returned. This parameter is optional and can be NULL.
/// @param Buffer A pointer representing a buffer to read the packet data into.
/// @param Length A pointer representing the length of Buffer. If Length is larger than the actual data length,
///               the actual data length is returned.
/// @return A status code indicating the function result.
HYPERV_API
NTSTATUS
HvVmbusChannelReadPacket(
  IN     PHVCHANNEL_DATA      ChannelData,
  IN OUT PVMBUS_PACKET_HEADER Header OPTIONAL,
  IN OUT PULONG               HeaderLength OPTIONAL,
  IN OUT PVOID                Data,
  IN OUT PULONG               Length
  );

HYPERV_API
NTSTATUS
HvVmbusChannelWritePacket(
  IN PHVCHANNEL_DATA    ChannelData,
  IN VMBUS_PACKET_TYPE  PacketType,
  IN BOOLEAN            ResponseRequired,
  IN ULONGLONG          TransactionId,
  IN PVOID              Buffer,
  IN ULONG              Length
  );

HYPERV_API
NTSTATUS
HvVmbusChannelWriteGpaPacket(
  IN PHVCHANNEL_DATA    ChannelData,
  IN PMDL               Mdl,
  IN PVOID              Buffer,
  IN ULONG              Length,
  IN BOOLEAN            ResponseRequired,
  IN ULONGLONG          TransactionId
  );

#endif
