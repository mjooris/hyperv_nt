//
// hvdrv.h
// Hyper-V shared driver definitions
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_DRV_
#define _HV_DRV_

#include "hvdev.h"
#include "vmbus.h"

//
// Implemented by each driver.
//
extern ULONG gDebugLevel;

#if DBG
#define HvDebugPrint(level, fmt, ...) { \
  if (level <= gDebugLevel) { DbgPrint(__FUNCTION__ "(): " fmt "\n", ##__VA_ARGS__); } \
}
#define HvDbgPrint(fmt, ...) { DbgPrint(__FUNCTION__ "(): " fmt "\n", ##__VA_ARGS__); }
#else
#define HvDebugPrint(level, fmt, ...)
#define HvDbgPrint(fmt, ...)
#endif

#ifdef HVVMBUS_EXPORT_API
#define HYPERV_API __declspec(dllexport)
#else
#define HYPERV_API __declspec(dllimport)
#endif

//
// VMBus device.
//
#define HV_VMBUS_NT_DEVICE_NAME     L"\\Device\\hvvmbus"
#define HV_VMBUS_DOS_DEVICE_NAME    L"\\DosDevices\\hvvmbus"

typedef PVOID HV_HANDLE, *PHV_HANDLE;

//
// VMBus channel event callback.
//
typedef void (*PHVCHANNEL_CALLBACK)(HV_HANDLE ChannelHandle, PVOID Context);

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

typedef VOID (*PHV_TIMER_ROUTINE) (PVOID Context);

//
// Hyper-V timer wrapper.
//
typedef struct {
  KTIMER            Timer;
  KDPC              Dpc;
  PHV_TIMER_ROUTINE Callback;
  PVOID             Context;
} HV_TIMER, *PHV_TIMER;

//
// Hyper-V util functions.
//

/// @brief Gets the debug level from the registry.
/// @param RegistryPath The registry path for the driver.
/// @return The debug level if one was found; otherwise 0.
HYPERV_API
ULONG
HvGetDebugLevel(
  IN PUNICODE_STRING  RegistryPath
  );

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

/// @brief Sets up a timer object.
/// @param Timer A pointer to the timer object.
/// @param Callback A pointer to the callback function to invoke when the timer expires.
/// @param Context A pointer to optional context data to pass to the callback function.
HYPERV_API
VOID
HvInitializeTimer(
  IN PHV_TIMER          Timer,
  IN PHV_TIMER_ROUTINE  Callback,
  IN PVOID              Context
  );

/// @brief Sets the interval at which the timer object should set the Signaled state to.
/// @param Timer A pointer to the timer object.
/// @param MsToWait The number of milliseconds until the timer object sets the Signaled state.
/// @return TRUE if the timer was already in the Signaled state; otherwise FALSE.
HYPERV_API
BOOLEAN
HvSetTimer(
  IN PHV_TIMER  Timer,
  IN ULONG      MsToWait
  );

/// @brief Cancels the timer object before the timer interval, if any, expires.
/// @param Timer A pointer to the timer object.
/// @return TRUE if the timer object was in the system timer queue; otherwise FALSE.
HYPERV_API
BOOLEAN
HvCancelTimer(
  IN PHV_TIMER  Timer
  );

HYPERV_API
NTSTATUS
HvGuidFromUnicodeString(
  IN  PUNICODE_STRING String,
  OUT PHV_GUID        Guid    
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

/// @brief Gets the VMBus channel for the channel that matches the requested type.
/// @param VmbusDeviceObject A pointer to the VMBus device object.
/// @param ChannelType A pointer to the channel type to search for.
/// @param ChannelId A pointer to the current channel ID.
/// @param ChannelHandle A pointer to place the channel handle
/// @return A status code indicating the function result.
HYPERV_API
NTSTATUS
HvVmbusGetNextChannel(
  IN     PDEVICE_OBJECT VmbusDeviceObject,
  IN     PHV_GUID       ChannelType,
  IN OUT PULONG         ChannelId,
     OUT PHV_HANDLE     ChannelHandle
  );

HYPERV_API
NTSTATUS
HvVmbusGetChannelInstance(
  IN     PDEVICE_OBJECT VmbusDeviceObject,
  IN     PHV_GUID       ChannelType,
  IN     PHV_GUID       ChannelInstanceId,
     OUT PHV_HANDLE     ChannelHandle
  );

HYPERV_API
NTSTATUS
HvVmbusGetVersion(
  IN  PDEVICE_OBJECT  VmbusDeviceObject,
  OUT PVMBUS_VERSION  Version
  );

HYPERV_API
VOID
HvVmbusChannelSetDebug(
  IN HV_HANDLE  ChannelHandle,
  IN ULONG      DebugLevel
  );

HYPERV_API
VOID
HvVmbusChannelSetStatsDebug(
  IN HV_HANDLE  ChannelHandle,
  IN BOOLEAN    Enable
  );

HYPERV_API
ULONG
HvVmbusChannelGetId(
  IN HV_HANDLE ChannelHandle
  );

HYPERV_API
VOID
HvVmbusChannelGetType(
  IN  HV_HANDLE ChannelHandle,
  OUT PHV_GUID  ChannelType
  );

HYPERV_API
VOID
HvVmbusChannelGetInstanceId(
  IN  HV_HANDLE ChannelHandle,
  OUT PHV_GUID  ChannelInstanceId
  );

HYPERV_API
NTSTATUS
HvVmbusChannelOpen(
  IN HV_HANDLE            ChannelHandle,
  IN ULONG                TxRingLength,
  IN ULONG                RxRingLength,
  IN PHVCHANNEL_CALLBACK  Callback OPTIONAL,
  IN PVOID                CallbackContext OPTIONAL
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
  IN     HV_HANDLE  ChannelHandle,
  IN     ULONG      Length,
     OUT PVOID      *Buffer,
     OUT PULONG     GpadlId
  );

/// @brief 
/// @param ChannelData 
/// @param Buffer 
/// @param Length 
/// @return 
HYPERV_API
NTSTATUS
HvVmbusChannelPeekPacket(
  IN     HV_HANDLE  ChannelHandle,
  IN OUT PVOID      Buffer,
  IN     ULONG      Length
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
  IN     HV_HANDLE            ChannelHandle,
  IN OUT PVMBUS_PACKET_HEADER Header OPTIONAL,
  IN OUT PULONG               HeaderLength OPTIONAL,
  IN OUT PVOID                Data,
  IN OUT PULONG               Length
  );

HYPERV_API
NTSTATUS
HvVmbusChannelWritePacket(
  IN HV_HANDLE          ChannelHandle,
  IN VMBUS_PACKET_TYPE  PacketType,
  IN PVOID              Buffer,
  IN ULONG              Length,
  IN BOOLEAN            ResponseRequired,
  IN ULONGLONG          TransactionId
  );

HYPERV_API
NTSTATUS
HvVmbusChannelWriteGpaPacket(
  IN HV_HANDLE  ChannelHandle,
  IN PMDL       Mdl,
  IN PVOID      Buffer,
  IN ULONG      Length,
  IN BOOLEAN    ResponseRequired,
  IN ULONGLONG  TransactionId
  );

#endif
