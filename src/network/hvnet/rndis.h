//
// rndis.h
// RNDIS definitions
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_RNDIS_
#define _HV_RNDIS_

#define RNDIS_MAJOR_VERSION		0x00000001
#define RNDIS_MINOR_VERSION		0x00000000

//
// RNDIS message status.
//
typedef ULONG RNDIS_STATUS;

#define RNDIS_STATUS_SUCCESS            NDIS_STATUS_SUCCESS
#define RNDIS_STATUS_FAILURE            NDIS_STATUS_FAILURE
#define RNDIS_STATUS_INVALID_DATA       NDIS_STATUS_INVALID_DATA
#define RNDIS_STATUS_NOT_SUPPORTED      NDIS_STATUS_NOT_SUPPORTED
#define RNDIS_STATUS_MEDIA_CONNECT      0x4001000B
#define RNDIS_STATUS_MEDIA_DISCONNECT   0x4001000C
#define RNDIS_STATUS_LINK_SPEED_CHANGE  0x40010013
#define RNDIS_STATUS_NETWORK_CHANGE     0x40010018

//
// RNDIS message type.
//
typedef enum {
  RndisMsgTypeCompletion          = 0x80000000,

  RndisMsgTypePacket              = 0x1,
  RndisMsgTypeInit                = 0x2,
  RndisMsgTypeInitComplete        = (RndisMsgTypeInit | RndisMsgTypeCompletion),
  RndisMsgTypeHalt                = 0x3,
  RndisMsgTypeQuery               = 0x4,
  RndisMsgTypeQueryComplete       = (RndisMsgTypeQuery | RndisMsgTypeCompletion),
  RndisMsgTypeSet                 = 0x5,
  RndisMsgTypeSetComplete         = (RndisMsgTypeSet | RndisMsgTypeCompletion),
  RndisMsgTypeReset               = 0x6,
  RndisMsgTypeResetComplete       = (RndisMsgTypeReset | RndisMsgTypeCompletion),
  RndisMsgTypeIndicate            = 0x7,
  RndisMsgTypeKeepAlive           = 0x8,
  RndisMsgTypeKeepAliveComplete   = (RndisMsgTypeKeepAlive | RndisMsgTypeCompletion)
} RNDIS_MSG_TYPE;

//
// RNDIS message header.
//
typedef struct {
  // Specifies the type of RNDIS message being sent.
  RNDIS_MSG_TYPE  Type;
  // Specifies the total length of the message, including this header.
  ULONG           Length;
} RNDIS_MSG_HEADER, *PRNDIS_MSG_HEADER;

//
// RNDIS data packet message.
//
typedef struct {
  // RNDIS message header.
  RNDIS_MSG_HEADER Header;

  // Offset in bytes from the start of the DataOffset field
  // in this message to the start of the data content. This must be a multiple of 4.
  ULONG DataOffset;
  // Length of the data content.
  ULONG DataLength;
  ULONG OobDataOffset;
  ULONG OobDataLength;
  ULONG OobNumDataElements;
  ULONG PerPacketInfoOffset;
  ULONG PerPacketInfoLength;
  // Reserved, set to zero.
  ULONG VcHandle;
  // Reserved, set to zero.
  ULONG Reserved;
} RNDIS_MSG_DATA_PACKET, *PRNDIS_MSG_DATA_PACKET;

//
// RNDIS initialization message.
//
typedef struct {
  // RNDIS message header.
  RNDIS_MSG_HEADER Header;

  // Host-specified request ID used to match to the
  // completion message sent by the device.
  ULONG RequestId;
  // RNDIS protocol major version.
  ULONG MajorVersion;
  // RNDIS protocol minor version.
  ULONG MinorVersion;
  // Maximum transfer size in bytes expected from the device.
  ULONG MaxTransferSize;
} RNDIS_MSG_INIT, *PRNDIS_MSG_INIT;

//
// RNDIS initialization completion message.
//
typedef struct {
  // RNDIS message header.
  RNDIS_MSG_HEADER Header;

  // Host-specified request ID used to match to the
  // completion message sent by the device.
  ULONG       RequestId;
  // Status code.
  NDIS_STATUS Status;
  // Highest RNDIS protocol major version supported.
  ULONG       MajorVersion;
  // Highest RNDIS protocol minor version supported.
  ULONG       MinorVersion;
  // Miniport driver flags.
  ULONG       DeviceFlags;
  // Medium supported by the device.
  ULONG       Medium;
  // Maximum RNDIS data messages supported per transfer.
  ULONG       MaxPacketsPerMessage;
  // Maximum transfer size supported.
  ULONG       MaxTransferSize;
  // RNDIS message alignment factor in powers of 2.
  ULONG       PacketAlignmentFactor;
  // Reserved, set to zero.
  ULONG       AfListOffset;
  // Reserved, set to zero.
  ULONG       AfListSize;
} RNDIS_MSG_INIT_COMPLETE, *PRNDIS_MSG_INIT_COMPLETE;

//
// RNDIS query OID message.
//
typedef struct {
  // RNDIS message header.
  RNDIS_MSG_HEADER Header;

  // Host-specified request ID used to match to the
  // completion message sent by the device.
  ULONG     RequestId;
  // The OID to query.
  NDIS_OID  Oid;
  // The length of the buffer containing input data for the request.
  ULONG     BufferLength;
  // The offset to the buffer from the beginning of the RequestId field
  // containing input data for the request. Hyper-V expects this to be a
  // non-zero number, where RNDIS specifies it should be zero if there is no data.
  ULONG     BufferOffset;
  // Reserved, set to zero.
  ULONG     DeviceVcHandle;
} RNDIS_MSG_QUERY_OID, *PRNDIS_MSG_QUERY_OID;

//
// RNDIS query OID completion message.
//
typedef struct {
  // RNDIS message header.
  RNDIS_MSG_HEADER Header;

  // Host-specified request ID used to match to the
  // completion message sent by the device.
  ULONG       RequestId;
  // Status of the OID query request.
  NDIS_STATUS Status;
  // The length of the buffer containing data from the query.
  ULONG       BufferLength;
  // The offset to the buffer from the beginning of the RequestId field
  // containing data from the query.
  ULONG       BufferOffset;
} RNDIS_MSG_QUERY_OID_COMPLETE, *PRNDIS_MSG_QUERY_OID_COMPLETE;

//
// RNDIS set OID message.
//
typedef struct {
  // RNDIS message header.
  RNDIS_MSG_HEADER Header;

  // Host-specified request ID used to match to the
  // completion message sent by the device.
  ULONG     RequestId;
  // The OID to set.
  NDIS_OID  Oid;
  // The length of the buffer containing input data for the request.
  ULONG     BufferLength;
  // The offset to the buffer from the beginning of the RequestId field
  // containing input data for the request. Hyper-V expects this to be a
  // non-zero number, where RNDIS specifies it should be zero if there is no data.
  ULONG     BufferOffset;
  // Reserved, set to zero.
  ULONG     DeviceVcHandle;
} RNDIS_MSG_SET_OID, *PRNDIS_MSG_SET_OID;

//
// RNDIS set OID completion message.
//
typedef struct {
  // RNDIS message header.
  RNDIS_MSG_HEADER Header;

  // Host-specified request ID used to match to the
  // completion message sent by the device.
  ULONG       RequestId;
  // Status of the OID set request.
  NDIS_STATUS Status;
} RNDIS_MSG_SET_OID_COMPLETE, *PRNDIS_MSG_SET_OID_COMPLETE;

//
// RNDIS reset message.
//
typedef struct {
  // RNDIS message header.
  RNDIS_MSG_HEADER Header;

  // Reserved, set to zero.
  ULONG Reserved;
} RNDIS_MSG_RESET, *PRNDIS_MSG_RESET;

//
// RNDIS reset completion message.
//
typedef struct {
  // RNDIS message header.
  RNDIS_MSG_HEADER Header;

  // Status of the reset request.
  NDIS_STATUS Status;
  // Indicates if addressing information was lost during th reset.
  ULONG       AddressingReset;
} RNDIS_MSG_RESET_COMPLETE, *PRNDIS_MSG_RESET_COMPLETE;

//
// RNDIS indicate message.
//
typedef struct {
  // RNDIS message header.
  RNDIS_MSG_HEADER Header;
  
  // Status of the indicate request.
  NDIS_STATUS Status;
  // The length of the buffer containing the status data.
  ULONG       BufferLength;
  // The offset to the buffer from the beginning of this message
  // containing the status data.
  ULONG       BufferOffset;
} RNDIS_MSG_INDICATE, *PRNDIS_MSG_INDICATE;

//
// RNDIS keep alive message.
//
typedef struct {
  // RNDIS message header.
  RNDIS_MSG_HEADER Header;

  // Host-specified request ID used to match to the
  // completion message sent by the device.
  ULONG RequestId;
} RNDIS_MSG_KEEP_ALIVE, *PRNDIS_MSG_KEEP_ALIVE;

//
// RNDIS keep alive completion message.
//
typedef struct {
  // RNDIS message header.
  RNDIS_MSG_HEADER Header;

  // Host-specified request ID used to match to the
  // completion message sent by the device.
  ULONG       RequestId;
  // Current status of the device.
  NDIS_STATUS Status;
} RNDIS_MSG_KEEP_ALIVE_COMPLETE, *PRNDIS_MSG_KEEP_ALIVE_COMPLETE;

//
// RNDIS message.
//
typedef union {
  RNDIS_MSG_HEADER              Header;
  RNDIS_MSG_DATA_PACKET         DataPacket;
  RNDIS_MSG_INIT                Init;
  RNDIS_MSG_INIT_COMPLETE       InitComplete;
  RNDIS_MSG_QUERY_OID           QueryOid;
  RNDIS_MSG_QUERY_OID_COMPLETE  QueryOidComplete;
  RNDIS_MSG_SET_OID             SetOid;
  RNDIS_MSG_SET_OID_COMPLETE    SetOidComplete;
  RNDIS_MSG_RESET               Reset;
  RNDIS_MSG_RESET_COMPLETE      ResetComplete;
  RNDIS_MSG_INDICATE            Indicate;
  RNDIS_MSG_KEEP_ALIVE          KeepAlive;
  RNDIS_MSG_KEEP_ALIVE_COMPLETE KeepAliveComplete;
} RNDIS_MSG, *PRNDIS_MSG;

#endif
