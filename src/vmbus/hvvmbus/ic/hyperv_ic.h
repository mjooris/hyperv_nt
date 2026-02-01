//
// hyperv_ic.h
// Hyper-V Integration Components definitions
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_HYPERV_IC_
#define _HV_HYPERV_IC_

#include "hvdrv.h"
#include "vmbus.h"

#pragma pack(push, 1)

//
// IC common.
//

typedef ULONG HV_IC_VERSION, *PHV_IC_VERSION;
#define MAKE_IC_VERSION(major, minor)    ((((minor) << 16) & 0xFFFF0000) | ((major) & 0x0000FFFF))
#define GET_IC_VERSION_MAJOR(version)    ((version) & 0xFFFF)
#define GET_IC_VERSION_MINOR(version)    (((version) >> 16) & 0xFFFF)

//
// IC framework versions.
//
#define HV_IC_VERSION_2008      MAKE_IC_VERSION(1, 0)
#define HV_IC_VERSION_V3        MAKE_IC_VERSION(3, 0)

//
// IC message types.
//
typedef USHORT HVIC_MESSAGE_TYPE;
enum {
  HvIcMessageTypeNegotiate     = 0,
  HvIcMessageTypeHeartbeat     = 1,
  HvIcMessageTypeKvpExchange   = 2,
  HvIcMessageTypeShutdown      = 3,
  HvIcMessageTypeTimeSync      = 4,
  HvIcMessageTypeVss           = 5,
  HvIcMessageTypeFileCopy      = 7
};

//
// Message flags.
//
#define HV_IC_FLAG_TRANSACTION   BIT0
#define HV_IC_FLAG_REQUEST       BIT1
#define HV_IC_FLAG_RESPONSE      BIT2

//
// IC message header.
//
typedef struct {
  ULONG             PipeFlags;
  ULONG             PipeMessages;
  // Framework version.
  VMBUS_VERSION     FrameworkVersion;
  // IC message type.
  HVIC_MESSAGE_TYPE Type;
  // Message version.
  VMBUS_VERSION     MessageVersion;
  // Length of data packet excluding the header.
  USHORT            DataLength;
  // Operation result.
  HV_RESULT         Result;     
  // Transaction ID.
  UCHAR             TransactionId;
  // Message flags.
  UCHAR             Flags;
  USHORT            Reserved;   
} HV_IC_MESSAGE_HEADER, *PHV_IC_MESSAGE_HEADER;

//
// IC negotiation message.
//
typedef struct {
  HV_IC_MESSAGE_HEADER Header;

  // Number of framework versions.
  USHORT        FrameworkVersionCount;
  // Number of message versions.
  USHORT        MessageVersionCount;
  ULONG         Reserved;
  // List of versions.
  VMBUS_VERSION Versions[];
} HV_IC_MESSAGE_NEGOTIATE, *PHV_IC_MESSAGE_NEGOTIATE;

//
// Heartbeat.
//

// Heartbeat versions.
#define HV_HEARTBEAT_VERSION_V1   MAKE_IC_VERSION(1, 0)
#define HV_HEARTBEAT_VERSION_V3   MAKE_IC_VERSION(3, 0)

// Heartbeat sequence message.
typedef struct {
  HV_IC_MESSAGE_HEADER Header;

  ULONGLONG Sequence;
  ULONG     Reserved[8];
} HV_IC_MESSAGE_MESSAGE_SEQUENCE, *PHV_IC_MESSAGE_MESSAGE_SEQUENCE;

// Heartbeat message.
typedef struct {
  union {
    HV_IC_MESSAGE_HEADER            Header;
    HV_IC_MESSAGE_NEGOTIATE         Negotiate;
    HV_IC_MESSAGE_MESSAGE_SEQUENCE  Heartbeat;
  };
} HV_IC_MESSAGE_HEARTBEAT, *PHV_IC_MESSAGE_HEARTBEAT;

#pragma pack(pop)

#endif
