//
// hvdrv.h
// Hyper-V shared driver definitions
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_DRV_
#define _HV_DRV_

#include <ntdef.h>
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
#define HvKdPrint(fmt, ...) { DbgPrint(__FUNCTION__ "(): " fmt "\n", ##__VA_ARGS__);}
#else
#define HvKdPrint(fmt, ...)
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
#define HV_VMBUS_CHANNEL_PATH     "\\Device\\hvchan%u"
#define FILE_DEVICE_HVVMBUS       0x00009F64
#define FILE_DEVICE_HVCHANNEL     0x00009F68

//
// VMBus channel data.
//
typedef struct _HVCHANNEL_DATA HVCHANNEL_DATA, *PHVCHANNEL_DATA;

//
// VMBus channel event callback.
//
typedef void (*PHVCHANNEL_CALLBACK)(PHVCHANNEL_DATA ChannelData, PVOID Context);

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
NTSTATUS
HvVmbusChannelOpen(
  IN OUT PHVCHANNEL_DATA      ChannelData,
  IN     ULONG                TxRingLength,
  IN     ULONG                RxRingLength,
  IN     PHVCHANNEL_CALLBACK  Callback OPTIONAL,
  IN     PVOID                CallbackContext OPTIONAL
  );

/// @brief Gets the next available packet in a VMBus channel's receive buffer.
/// @param ChannelData A pointer to the VMBus channel data.
/// @param Type A pointer to place the packet type into. This parameter can be NULL.
/// @param HeaderLength A pointer to place the packet header length into. This parameter can be NULL.
/// @param DataLength A pointer to place the packet data length into. This parameter can be NULL.
/// @return A status code indicating the function result.
HYPERV_API
NTSTATUS
HvVmbusChannelGetAvailablePacket(
  IN  PHVCHANNEL_DATA     ChannelData,
  OUT PVMBUS_PACKET_TYPE  Type OPTIONAL,
  OUT PULONG              HeaderLength OPTIONAL,
  OUT PULONG              DataLength OPTIONAL
  );

/// @brief Reads the next available packet from a VMBus channel's receive buffer.
/// @param ChannelData A pointer to the VMBus channel data.
/// @param Header A pointer representing a buffer to read the packet header into. This parameter can be NULL.
/// @param HeaderLength A pointer to the length of Header. If HeaderLength is larger than the actual header length,
///                     the actual header length is returned. This parameter can be NULL.
/// @param Buffer A pointer representing a buffer to read the packet data into.
/// @param Length A pointer representing the length of Buffer. If Length is larger than the actual data length,
///               the actual data length is returned.
/// @return A status code indicating the function result.
HYPERV_API
NTSTATUS
HvVmbusChannelReadPacket(
  IN     PHVCHANNEL_DATA  ChannelData,
  IN OUT PVOID            Header OPTIONAL,
  IN OUT PULONG           HeaderLength OPTIONAL,
  IN OUT PVOID            Buffer,
  IN OUT PULONG           Length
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

// Not defined in NTDDK, but available.
NTSYSAPI
int
sprintf(
  char *s,
  const char *format,
  ...
  );

#endif
