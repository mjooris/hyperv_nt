//
// hyperv.h
// Hyper-V VMBus interface definitions
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_VMBUS_
#define _HV_VMBUS_

#include "hyperv.h"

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

//
// VMBus version structure.
//
typedef struct {
  USHORT Major;
  USHORT Minor;
} VMBUS_VERSION, *PVMBUS_VERSION;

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
#define VMBUS_VERSION_WS2008        { 0, 13 }
#define VMBUS_VERSION_WS2008R2      { 1, 1 }
#define VMBUS_VERSION_WIN8          { 2, 4 }
#define VMBUS_VERSION_WIN8_1        { 3, 0 }
#define VMBUS_VERSION_WIN10         { 4, 0 }
#define VMBUS_VERSION_WIN10_V4_1    { 4, 1 }
#define VMBUS_VERSION_WIN10_V5      { 5, 0 }
#define VMBUS_VERSION_WIN10_V5_1    { 5, 1 }
#define VMBUS_VERSION_WIN10_V5_2    { 5, 2 }
#define VMBUS_VERSION_WIN10_V5_3    { 5, 3 }

//
// VMBus device type IDs.
//
// Heartbeat (57164f39-9115-4e78-ab55-382f3bd5422d)
#define VMBUS_ID_ICHEARTBEAT      { 0x57164F39, 0x9115, 0x4E78, { 0xAB, 0x55, 0x38, 0x2F, 0x3b, 0xD5, 0x42, 0x2D } }
// Guest shutdown (0e0b6031-5213-4934-818b-38d90ced39db)
#define VMBUS_ID_ICSHUTDOWN       { 0x0E0B6031, 0x5213, 0x4934, { 0x81, 0x8B, 0x38, 0xD9, 0x0C, 0xED, 0x39, 0xDB } }
// Synthetic keyboard (f912ad6d-2b17-48ea-bd65-f927a61c7684)
#define VMBUS_ID_KEYBOARD         { 0xF912AD6D, 0x2B17, 0x48EA, { 0xBD, 0x65, 0xF9, 0x27, 0xA6, 0x1C, 0x76, 0x84 } }
// Synthetic mouse (cfa8b69e-5b4a-4cc0-b98b-8ba1a1f3f95a)
#define VMBUS_ID_MOUSE            { 0xCFA8B69E, 0x5B4A, 0x4CC0, { 0xB9, 0x8B, 0x8B, 0xA1, 0xA1, 0xF3, 0xF9, 0x5A } }
// Synthetic network (f8615163-df3e-46c5-913f-f2d2f965ed0e)
#define VMBUS_ID_NETWORK          { 0xF8615163, 0xDF3E, 0x46C5, { 0x91, 0x3F, 0xF2, 0xD2, 0xF9, 0x65, 0xED, 0x0E } }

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
  VmbusMessageTypeCreateGpadlPages        = 9,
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
  // VMBus message header.
  VMBUS_MESSAGE_HEADER Header;

  // Fixed VMBus device type GUID.
  HV_GUID   ChannelType;
  // Unique VMBus instance GUID.
  HV_GUID   InstanceId;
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
  // VMBus message header.
  VMBUS_MESSAGE_HEADER Header;

  // Channel ID that was opened.
  ULONG     ChannelId;
  //
  ULONG     OpenId;
  // Channel open result.
  HV_RESULT Result;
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
// VmbusMessageTypeCreateGpadlPages
//
// Sent from the guest to the Hyper-V host when creating a new
//   Guest Physical Address Descriptor List (GPADL). One or more are sent if there
//   are more pages than can fit in VmbusMessageTypeCreateGpadl.
//
typedef struct {
  VMBUS_MESSAGE_HEADER Header;

  // GPADL message number.
  ULONG           MessageNumber;
  // Guest-specified ID identifying this GPADL.
  ULONG           GpadlId;
  // Array of page numbers encompassing the range.
  ULARGE_INTEGER  Pfns[];
} VMBUS_MESSAGE_CREATE_GPADL_PAGES, *PVMBUS_MESSAGE_CREATE_GPADL_PAGES;
#define VMBUS_MESSAGE_CREATE_GPADL_PAGES_MAX_PFNS \
  ((HYPERCALL_MAX_DATA_SIZE - sizeof (VMBUS_MESSAGE_CREATE_GPADL_PAGES)) / sizeof (ULARGE_INTEGER))

//
// VmbusMessageTypeCreateGpadlResponse
//
// Sent from the Hyper-V host to the guest when the GPADL creation has completed.
//
typedef struct {
  VMBUS_MESSAGE_HEADER Header;

  // Channel ID.
  ULONG     ChannelId;
  // Guest-specified ID identifying this GPADL.
  ULONG     GpadlId;
  // GPADL creation result.
  HV_RESULT Result;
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
  VMBUS_VERSION ProtocolVersion;
  ULONG         TargetProcessor;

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
  //
  // Current write and read indexes in bytes from the start of the ring.
  // When both indexes are equal the ring is empty.
  //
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

  ULONG Reserved[12];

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
  volatile ULONGLONG GuestToHostInterruptCount;

  // Ring buffer data.
  UCHAR Buffer[];
} VMBUS_RING_BUFFER, *PVMBUS_RING_BUFFER;

//
// VMBus packet types.
//
typedef USHORT VMBUS_PACKET_TYPE, *PVMBUS_PACKET_TYPE;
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

#define VMBUS_PACKET_FLAGS_RESPONSE_REQUIRED    BIT0

#define VMBUS_PACKET_SIZE_SHIFT   3

#define VMBUS_PACKET_ALIGN(a)           (((a) + (sizeof (ULARGE_INTEGER) - 1)) &~ (sizeof (ULARGE_INTEGER) - 1))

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
  // Transaction ID, typically used to match completion responses to requests.
  ULARGE_INTEGER    TransactionId;
} VMBUS_PACKET_HEADER, *PVMBUS_PACKET_HEADER;

typedef struct {
  ULONG Length;
  ULONG Offset;
} VMBUS_TRANSFER_RANGE, *PVMBUS_TRANSFER_RANGE;

//
// VMBus transfer ranges packet header.
//
typedef struct {
  VMBUS_PACKET_HEADER Header;

  USHORT  TransferPagesetId;
  UCHAR   SenderOwnsSets;
  UCHAR   Reserved;
  ULONG   RangeCount;

  VMBUS_TRANSFER_RANGE  Ranges[];
} VMBUS_TRANSFER_RANGES_PACKET, *PVMBUS_TRANSFER_RANGES_PACKET;

typedef struct {
  ULONG     Length;
  ULONG     Offset;
  ULONGLONG Pfn;
} VMBUS_GPA, *PVMBUS_GPA;

//
// VMBus GPA (Guest Physical Address) packet.
//
#define VMBUS_MAX_GPA_COUNT     32
typedef struct {
  VMBUS_PACKET_HEADER Header;
  ULONG               Reserved;

  // Number of pages in array.
  ULONG               GpaCount;
  // Pages array.
  VMBUS_GPA           GpaList[];
} VMBUS_PACKET_GPA, *PVMBUS_PACKET_GPA;

#pragma pack(pop)

#endif
