//
// hyperv_net.h
// Hyper-V network definitions
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_HYPERV_NET_
#define _HV_HYPERV_NET_

#include "hvdrv.h"
#include "vmbus.h"

#pragma pack(push, 1)

//
// Protocol versions.
//
typedef enum {
  HyperVNetProtocolVersion1   = 0x00002,
  HyperVNetProtocolVersion2   = 0x30002,
  HyperVNetProtocolVersion4   = 0x40000,
  HyperVNetProtocolVersion5   = 0x50000,
  HyperVNetProtocolVersion6   = 0x60000,
  HyperVNetProtocolVersion61  = 0x60001
} HYPERV_NET_PROTOCOL_VERSION;

//
// Message types.
//
typedef enum {
  HyperVNetMsgTypeNone          = 0,

  // Initialization messages.
  HyperVNetMsgTypeInitVersion   = 1,
  HyperVNetMsgTypeInitComplete  = 2,

  // V1 protocol messages.
  HyperVNetMsgTypeV1SendNdisVersion               = 100,
  HyperVNetMsgTypeV1SendRxBuffer,
  HyperVNetMsgTypeV1SendRxBufferComplete,
  HyperVNetMsgTypeV1RevokeRxBuffer,
  HyperVNetMsgTypeV1SendTxBuffer,
  HyperVNetMsgTypeV1SendTxBufferComplete,
  HyperVNetMsgTypeV1RevokeTxBuffer,
  HyperVNetMsgTypeV1SendRndisPacket,
  HyperVNetMsgTypeV1SendRndisPacketComplete
} HYPERV_NET_MSG_TYPE;

//
// Message status codes.
//
typedef enum {
  HyperVNetMsgStatusNone          = 0,
  HyperVNetMsgStatusSuccess,
  HyperVNetMsgStatusFailure,
  HyperVNetMsgStatusProtocolTooNew,
  HyperVNetMsgStatusProtocolTooOld,
  HyperVNetMsgStatusInvalidRndisPacket,
  HyperVNetMsgStatusBusy,
  HyperVNetMsgStatusProtocolUnsupported,
  HyperVNetMsgStatusMaximum
} HYPERV_NET_MSG_STATUS;

//
// Initialization messages (all protocol versions).
//

//
// Initialization message.
// Sent during initial setup after opening the VMBus channel.
//
typedef struct {
  // Min version supported by the driver.
  HYPERV_NET_PROTOCOL_VERSION   MinVersion;
  // Max version supported by the driver.
  HYPERV_NET_PROTOCOL_VERSION   MaxVersion;
} HYPERV_NET_MSG_INIT_VERSION, *PHYPERV_NET_MSG_INIT_VERSION;

//
// Message from Hyper-V in response to HYPERV_NET_MSG_INIT_VERSION.
//
typedef struct {
  // Version.
  HYPERV_NET_PROTOCOL_VERSION NegotiatedVersion;
  ULONG                       MaxMdlChainLength;
  // Status code.
  HYPERV_NET_MSG_STATUS       Status;
} HYPERV_NET_MSG_INIT_COMPLETE, *PHYPERV_NET_MSG_INIT_COMPLETE;

//
// Init message union.
//
typedef union {
  HYPERV_NET_MSG_INIT_VERSION   InitVersion;
  HYPERV_NET_MSG_INIT_COMPLETE  InitComplete;
} HYPERV_NET_MSG_INIT, *PHYPERV_NET_MSG_INIT;

//
// Protocol v1 messages.
//

//
// Message sent to Hyper-V containing the NDIS version.
//
typedef struct {
  // Major NDIS version.
  ULONG Major;
  // Minor NDIS version.
  ULONG Minor;
} HYPERV_NET_MSG_V1_SEND_NDIS_VERSION, *PHYPERV_NET_MSG_V1_SEND_NDIS_VERSION;

//
// Message sent to Hyper-V containing the GPADL describing the receive buffer.
//
typedef struct {
  // ID of GPADL containing the buffer.
  ULONG  GpadlId;
  // Buffer ID.
  USHORT Id;
} HYPERV_NET_MSG_V1_SEND_RX_BUFFER, *PHYPERV_NET_MSG_V1_SEND_RX_BUFFER;

typedef struct {
  ULONG StartOffset;
  ULONG SubAllocationSize;
  ULONG NumSubAllocations;
  ULONG EndOffset;
} HYPERV_NET_MSG_V1_RX_BUFFER_SECTION, *PHYPERV_NET_MSG_V1_RX_BUFFER_SECTION;

//
// Response message from Hyper-V containing the receive buffer status.
//
typedef struct {
  // Status code.
  HYPERV_NET_MSG_STATUS Status;
  // Number of buffer sections.
  ULONG                 NumSections;

  //
  // A receive buffer is split into two portions, a large section and a small section.
  // These are then suballocated by a certain size.
  //
  // For example, the following break up of the receive buffer has 6
  // large suballocations and 10 small suballocations.
  //
  //
  //
  // |            Large Section          |  |   Small Section   |
  // ------------------------------------------------------------
  // |     |     |     |     |     |     |  | | | | | | | | | | |
  // |                                      |
  // LargeOffset                            SmallOffset
  //
  HYPERV_NET_MSG_V1_RX_BUFFER_SECTION Sections[1];
} HYPERV_NET_MSG_V1_SEND_RX_BUFFER_COMPLETE, *PHYPERV_NET_MSG_V1_SEND_RX_BUFFER_COMPLETE;

//
// Message sent to Hyper-V indicating the receive buffer is to be revoked.
//
typedef struct {
  // Receive buffer ID.
  USHORT Id;
} HYPERV_NET_MSG_V1_REVOKE_RX_BUFFER, *PHYPERV_NET_MSG_V1_REVOKE_RX_BUFFER;

//
// Message sent to Hyper-V containing the GPADL describing the transmit buffer.
//
typedef struct {
  // ID of GPADL containing the buffer.
  ULONG  GpadlId;
  // Buffer ID.
  USHORT Id;
} HYPERV_NET_MSG_V1_SEND_TX_BUFFER, *PHYPERV_NET_MSG_V1_SEND_TX_BUFFER;

//
// Response message from Hyper-V containing the transmit buffer status.
//
typedef struct {
  // Status code.
  HYPERV_NET_MSG_STATUS Status;
  // Transmit section length.
  ULONG                 SectionLength;
} HYPERV_NET_MSG_V1_SEND_TX_BUFFER_COMPLETE, *PHYPERV_NET_MSG_V1_SEND_TX_BUFFER_COMPLETE;

//
// Message sent to Hyper-V indicating the transmit buffer is to be revoked.
//
typedef struct {
  // Transmit buffer ID.
  USHORT Id;
} HYPERV_NET_MSG_V1_REVOKE_TX_BUFFER, *PHYPERV_NET_MSG_V1_REVOKE_TX_BUFFER;

//
// RNDIS channel type.
//
typedef enum {
  HyperVNetRndisChannelTypeData     = 0,
  HyperVNetRndisChannelTypeControl  = 1
} HYPERV_NET_RNDIS_CHANNEL_TYPE;

#define HYPERV_NET_RNDIS_TX_SECTION_INVALID     0xFFFFFFFF

//
// Message to and from Hyper-V used for transmitting and receiving RNDIS packets.
//
typedef struct {
  // RNDIS channel type.
  HYPERV_NET_RNDIS_CHANNEL_TYPE ChannelType;

  // Index into the transmit buffer containing the data.
  // 0xFFFFFFFF indicates the transmit buffer is not being used and data was sent via another method.
  ULONG TxSectionIndex;
  // Size of the data.
  ULONG TxSectionSize;
} HYPERV_NET_MSG_V1_SEND_RNDIS_PKT, *PHYPERV_NET_MSG_V1_SEND_RNDIS_PKT;

//
// Message to and from Hyper-V that is received after a HYPERV_NET_MSG_V1_SEND_RNDIS_PKT message was successfully sent.
//
typedef struct {
  // Status code.
  HYPERV_NET_MSG_STATUS Status;
} HYPERV_NET_MSG_V1_SEND_RNDIS_PKT_COMPLETE, *PHYPERV_NET_MSG_V1_SEND_RNDIS_PKT_COMPLETE;

//
// V1 message union.
//
typedef union {
  HYPERV_NET_MSG_V1_SEND_NDIS_VERSION         SendNDISVersion;
  HYPERV_NET_MSG_V1_SEND_RX_BUFFER            SendRxBuffer;
  HYPERV_NET_MSG_V1_SEND_RX_BUFFER_COMPLETE   SendRxBufferComplete;
  HYPERV_NET_MSG_V1_REVOKE_RX_BUFFER          RevokeRxBuffer;
  HYPERV_NET_MSG_V1_SEND_TX_BUFFER            SendTxBuffer;
  HYPERV_NET_MSG_V1_SEND_TX_BUFFER_COMPLETE   SendTxBufferComplete;
  HYPERV_NET_MSG_V1_SEND_RNDIS_PKT            SendRndisPkt;
  HYPERV_NET_MSG_V1_SEND_RNDIS_PKT_COMPLETE   SendRndisPktComplete;
} HYPERV_NET_MSG_V1, *PHYPERV_NET_MSG_V1;

//
// Complete message structure.
//
typedef struct {
  HYPERV_NET_MSG_TYPE   Type;

  union {
    HYPERV_NET_MSG_INIT Init;
    HYPERV_NET_MSG_V1   V1;
  };

  // Padding. TODO: required for now for some reason, otherwise Hyper-V rejects message
  UCHAR Padding[sizeof (HYPERV_NET_MSG_INIT)];
} HYPERV_NET_MSG, *PHYPERV_NET_MSG;

#pragma pack(pop)

#endif
