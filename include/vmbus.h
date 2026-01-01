//
// hyperv.h
// Hyper-V VMBus interface definitions
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_VMBUS_
#define _HV_VMBUS_

#include <ntdef.h>

#pragma pack(push, 1)

//
// Default VMBus interrupt slots on SynIC for messages and timers.
//
#define VMBUS_INTERRUPT_MESSAGE   2
#define VMBUS_INTERRUPT_TIMER     4 

// Zero is not a valid GPADL ID, use it as default.
#define VMBUS_GPADL_NULL       0
// Maximum possible pages for a single GPADL.
#define VMBUS_GPADL_MAX_PAGES  8192

// VMBus 32-bit version macro.
typedef ULONG VMBUS_VER;
#define VMBUS_VERSION(major, minor)   ((((major) << 16) & 0xFFFF0000) | ((minor) & 0xFFFF))

//
// VMBus protocol versions.
//
// 0.13 - Windows Server 2008
// 1.1  - Windows Server 2008 R2
// 2.4  - Windows 8 and Server 2012
// 3.0  - Windows 8.1 and Server 2012 R2
// 4.0  - Windows 10 v1607 and Server 2016
// 4.1  - Windows 10 v1709
// 5.0  - Windows 10 (newer)
// 5.1  - Windows 10 v1803
// 5.2  - Windows 10 v1809 and Server 2019
// 5.3  - Windows Server 2022
//
#define VMBUS_VERSION_WS2008        VMBUS_VERSION(0, 13)
#define VMBUS_VERSION_WS2008R2      VMBUS_VERSION(1, 1)
#define VMBUS_VERSION_WIN8          VMBUS_VERSION(2, 4)
#define VMBUS_VERSION_WIN8_1        VMBUS_VERSION(3, 0)
#define VMBUS_VERSION_WIN10         VMBUS_VERSION(4, 0)
#define VMBUS_VERSION_WIN10_V4_1    VMBUS_VERSION(4, 1)
#define VMBUS_VERSION_WIN10_V5      VMBUS_VERSION(5, 0)
#define VMBUS_VERSION_WIN10_V5_1    VMBUS_VERSION(5, 1)
#define VMBUS_VERSION_WIN10_V5_2    VMBUS_VERSION(5, 2)
#define VMBUS_VERSION_WIN10_V5_3    VMBUS_VERSION(5, 3)

//
// VMBus message types.
//
typedef enum {
  VmbusMessageTypeInvalid                 = 0,
  VmbusMessageTypeChannelOffer            = 1,
  VmbusMessageTypeRescindChannelOffer     = 2,
  VmbusMessageTypeRequestChannels         = 3,
  VmbusMessageTypeRequestChannelsDone     = 4,
  VmbusMessageTypeOpenChannel             = 5,
  VmbusMessageTypeOpenChannelResponse     = 6,
  VmbusMessageTypeCloseChannel            = 7,
  VmbusMessageTypeCreateGpadl             = 8,
  VmbusMessageTypeCreateGpadlAdditional   = 9,
  VmbusMessageTypeCreateGpadlResponse     = 10,
  VmbusMessageTypeTeardownGpadl           = 11,
  VmbusMessageTypeTeardownGpadlResponse   = 12,
  VmbusMessageTypeFreeChannel             = 13,
  VmbusMessageTypeConnect                 = 14,
  VmbusMessageTypeConnectResponse         = 15,
  VmbusMessageTypeDisconnect              = 16,
  VmbusMessageTypeDisconnectResponse      = 17,
  VmbusMessageTypeModifyChannel           = 22,
  VmbusMessageTypeModifyChannelResponse   = 24,
  VmbusMessageTypeMax
} VMBUS_MESSAGE_TYPE;

// The size of the user defined data buffer for non-pipe offers.
#define VMBUS_CHANNEL_OFFER_MAX_USER_BYTES      120

//
// VMBus message header.
//
typedef struct {
  VMBUS_MESSAGE_TYPE  MessageType;
  ULONG               Reserved;
} VMBUS_MESSAGE_HEADER, *PVMBUS_MESSAGE_HEADER;

//
// VmbusMessageTypeChannelOffer
//
// Sent from the Hyper-V host to the guest when a new channel is
//   attached, or in response to VmbusMessageTypeRequestChannels.
//
typedef struct {
  VMBUS_MESSAGE_HEADER Header;

  GUID      ChannelType;
  GUID      InstanceId;
  ULONGLONG Reserved1[2]; // TODO not reserved anymore?
  USHORT    Flags;
  USHORT    MmioSizeMb;

  union {
    struct {
      UCHAR Data[VMBUS_CHANNEL_OFFER_MAX_USER_BYTES];
    } Standard;
    struct {
      ULONG Mode;
      UCHAR Data[116];
    } Pipe;
  };

  USHORT    ChannelSubIdx;
  USHORT    Reserved2;
  ULONG     ChannelId;
  UCHAR     MonitorId;

  //
  // Windows Server 2008 R2 and newer.
  //
  UCHAR     MonitorAllocated : 1;
  UCHAR     Reserved3 : 7;
  USHORT    DedicatedInterrupt : 1;
  USHORT    Reserved4 : 15;
  ULONG     ConnectionId;
} VMBUS_MESSAGE_CHANNEL_OFFER, *PVMBUS_MESSAGE_CHANNEL_OFFER;

//
// VmbusMessageTypeRescindChannelOffer
//
// Sent from the Hyper-V host to the guest when a channel is removed.
//
typedef struct {
  VMBUS_MESSAGE_HEADER Header;

  // Channel ID of the new channel.
  ULONG ChannelId;
} VMBUS_MESSAGE_RESCIND_CHANNEL_OFFER, *PVMBUS_MESSAGE_RESCIND_CHANNEL_OFFER;

//
// VmbusMessageTypeRequestChannels
//
// Sent from the guest to the Hyper-V host to return the list of currently attached channels.
//
typedef struct {
  VMBUS_MESSAGE_HEADER Header;
} VMBUS_MESSAGE_REQUEST_CHANNELS, *PVMBUS_MESSAGE_REQUEST_CHANNELS;

//
// VmbusMessageTypeRequestChannelsDone
//
// Sent from the Hyper-V host to the guest when all attached channels have
//   been sent in response to VmbusMessageTypeRequestChannels.
//
typedef struct {
  VMBUS_MESSAGE_HEADER Header;
} VMBUS_MESSAGE_REQUEST_CHANNELS_DONE, *PVMBUS_MESSAGE_REQUEST_CHANNELS_DONE;

//
// VmbusMessageTypeOpenChannel
//
// Sent from the guest to the Hyper-V host to open a VMBus channel.
//
typedef struct {
  VMBUS_MESSAGE_HEADER Header;

  // Channel ID being opened.
  ULONG ChannelId;
  //
  ULONG OpenId;
  // GPADL ID of the ring buffer.
  ULONG RingBufferGpadlId;
  //
  ULONG TargetCpuId;
  // Page offset of the RX ring within the ring buffer.
  ULONG RingBufferRxPageOffset;
  //
  UCHAR UserData[VMBUS_CHANNEL_OFFER_MAX_USER_BYTES];
} VMBUS_MESSAGE_OPEN_CHANNEL, *PVMBUS_MESSAGE_OPEN_CHANNEL;

//
// VmbusMessageTypeOpenChannelResponse
//
// Sent from the guest to the Hyper-V host to open a VMBus channel.
//
typedef struct {
  VMBUS_MESSAGE_HEADER Header;

  // Channel ID that was opened.
  ULONG ChannelId;
  //
  ULONG OpenId;
  // Channel open status.
  ULONG Status;
} VMBUS_MESSAGE_OPEN_CHANNEL_RESPONSE, *PVMBUS_MESSAGE_OPEN_CHANNEL_RESPONSE;

//
// VmbusMessageTypeCloseChannel
//
// Sent from the guest to the Hyper-V host when closing a VMBus channel.
//
typedef struct {
  VMBUS_MESSAGE_HEADER Header;

  // Channel ID to close.
  ULONG ChannelId;
} VMBUS_MESSAGE_CLOSE_CHANNEL, *PVMBUS_MESSAGE_CLOSE_CHANNEL;

//
// VmbusMessageTypeCreateGpadl
//
// Sent from the guest to the Hyper-V host when creating a new
//   Guest Physical Address Descriptor List (GPADL).
//
typedef struct {
  VMBUS_MESSAGE_HEADER Header;

  // Channel ID.
  ULONG         ChannelId;
  // Guest-specified ID identifying this GPADL.
  ULONG         GpadlId;
  // Total length of all range structures.
  USHORT        TotalRangeArrayLength;
  // Range count.
  USHORT        RangeCount;
  // Buffer descriptors. Only one range is supported by this driver.
  HV_GPADL_RANGE Range;
} VMBUS_MESSAGE_CREATE_GPADL, *PVMBUS_MESSAGE_CREATE_GPADL;
#define VMBUS_MESSAGE_CREATE_GPADL_MAX_PFNS \
  ((HYPERCALL_MAX_DATA_SIZE - sizeof (VMBUS_MESSAGE_CREATE_GPADL)) / sizeof (ULARGE_INTEGER))

//
// VmbusMessageTypeCreateGpadlResponse
//
// Sent from the Hyper-V host to the guest when the GPADL creation has completed.
//
typedef struct {
  VMBUS_MESSAGE_HEADER Header;

  // Channel ID.
  ULONG ChannelId;
  // Guest-specified ID identifying this GPADL.
  ULONG GpadlId;
  // GPADL creation status.
  ULONG Status;
} VMBUS_MESSAGE_CREATE_GPADL_RESPONSE, *PVMBUS_MESSAGE_CREATE_GPADL_RESPONSE;

//
// VmbusMessageTypeFreeChannel
//
// Sent from the guest to the Hyper-V host when freeing a VMBus channel ID for
//   later use by Hyper-V.
//
typedef struct {
  VMBUS_MESSAGE_HEADER Header;

  // Channel ID to free.
  ULONG ChannelId;
} VMBUS_MESSAGE_FREE_CHANNEL, *PVMBUS_MESSAGE_FREE_CHANNEL;

//
// VmbusMessageTypeConnect
//
// Sent from the guest to the Hyper-V host when connecting to the VMBus.
//
typedef struct {
  VMBUS_MESSAGE_HEADER Header;

  // VMBus version to connect with.
  VMBUS_VER ProtocolVersion;
  ULONG     TargetProcessor;

  PHYSICAL_ADDRESS EventFlagsAddress;
  PHYSICAL_ADDRESS Monitor1Address;
  PHYSICAL_ADDRESS Monitor2Address;
} VMBUS_MESSAGE_CONNECT, *PVMBUS_MESSAGE_CONNECT;

//
// VmbusMessageTypeConnectResponse
//
// Sent from the Hyper-V host to the guest in response
//   to VmbusMessageTypeConnect indicating if connection is supported.
//
typedef struct {
  VMBUS_MESSAGE_HEADER Header;

  UCHAR   Supported;
  UCHAR   ConnectionState;
  USHORT  Reserved;
  ULONG   MessageConnectionId;
} VMBUS_MESSAGE_CONNECT_RESPONSE, *PVMBUS_MESSAGE_CONNECT_RESPONSE;

//
// VmbusMessageTypeDisconnect
//
// Sent from the guest to the Hyper-V host when disconnecting from the VMBus.
//
typedef struct {
  VMBUS_MESSAGE_HEADER Header;
} VMBUS_MESSAGE_DISCONNECT, *PVMBUS_MESSAGE_DISCONNECT;

typedef union {
  VMBUS_MESSAGE_HEADER                  Header;

  VMBUS_MESSAGE_CHANNEL_OFFER           ChannelOffer;
  VMBUS_MESSAGE_RESCIND_CHANNEL_OFFER   RescindChannelOffer;
  VMBUS_MESSAGE_REQUEST_CHANNELS        RequestChannels;
  VMBUS_MESSAGE_REQUEST_CHANNELS_DONE   RequestChannelsDone;
  VMBUS_MESSAGE_OPEN_CHANNEL            OpenChannel;
  VMBUS_MESSAGE_OPEN_CHANNEL_RESPONSE   OpenChannelResponse;
  VMBUS_MESSAGE_CREATE_GPADL            CreateGpadl;
  VMBUS_MESSAGE_CREATE_GPADL_RESPONSE   CreateGpadlResponse;
  VMBUS_MESSAGE_CLOSE_CHANNEL           CloseChannel;
  VMBUS_MESSAGE_FREE_CHANNEL            FreeChannel;
  VMBUS_MESSAGE_CONNECT                 Connect;
  VMBUS_MESSAGE_CONNECT_RESPONSE        ConnectResponse;
  VMBUS_MESSAGE_DISCONNECT              Disconnect;
} *PVMBUS_MESSAGE;

//
// VMBus ring buffer structure.
//
typedef struct {
  // Current write and read indexes in bytes of the ring.
  // The ring is empty when both are equal.
  volatile ULONG WriteIndex;
  volatile ULONG ReadIndex;

  //
  // Interrupt mask, values are either 0 or 1.
  //
  // For a transmit ring, host can set this to 1 which indicates we
  // do not need to notify the host.
  //
  // For a receive ring, we can set this to 1 to prevent host
  // from sending us interrupts.
  //
  volatile ULONG InterruptMask;

  volatile ULONG PendingSendSize;

  ULONG Reserved[2];

  union {
    struct {
      ULONG PendingSendSizeSupported : 1;
    };
    ULONG Value;
  } Features;

  // Padding to ensure data buffer is page-aligned.
  UCHAR Reserved2[PAGE_SIZE - 76];

  //
  // Guest to host interrupt count
  //
  // For transmit rings, this counts the guest signaling the host
  // when this ring changes from empty to not empty.
  // For receive rings, this counts the guest signaling the host
  // when this ring changes from full to not full.
  //
  volatile ULARGE_INTEGER GuestToHostInterruptCount;

  // Ring buffer data.
  UCHAR Buffer[];
} VMBUS_RING_BUFFER, *PVMBUS_RING_BUFFER;

//
// VMBus packet types.
//
typedef USHORT VMBUS_PACKET_TYPE;
enum {
  VmbusPacketTypeInvalid                    = 0,
  VmbusPacketTypeSynch                      = 1,
  VmbusPacketTypeAddTransferPageset         = 2,
  VmbusPacketTypeRemoveTransferPageset      = 3,
  VmbusPacketTypeEstablishGpadl             = 4,
  VmbusPacketTypeTeardownGpadl              = 5,
  VmbusPacketTypeDataInband                 = 6,
  VmbusPacketTypeDataUsingTransferPages     = 7,
  VmbusPacketTypeDataUsingGpadl             = 8,
  VmbusPacketTypeDataUsingGpaDirect         = 9,
  VmbusPacketTypeCancelRequest              = 10,
  VmbusPacketTypeCompletion                 = 11,
  VmbusPacketTypeDataUsingAdditionalPacket  = 12,
  VmbusPacketTypeAdditionalData             = 13,
  VmbusPacketTypeMax
};

//
// VMBus packet header.
//
typedef struct {
  // Packet type.
  VMBUS_PACKET_TYPE Type;
  // Header length as a multiple of 8 bytes.
  USHORT            HeaderLength;
  // Total packet length as a multiple of 8 bytes.
  USHORT            TotalLength;
  // Packet flags.
  USHORT            Flags;
  // Transaction ID.
  ULARGE_INTEGER    TransactionId;
} VMBUS_PACKET_HEADER, *PVMBUS_PACKET_HEADER;


#pragma pack(pop)

#endif
