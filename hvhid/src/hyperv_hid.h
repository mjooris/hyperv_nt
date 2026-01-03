//
// hyperv_hid.h
// Hyper-V HID definitions
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_HYPERV_HID_
#define _HV_HYPERV_HID_

#include <ntdef.h>
#include "vmbus.h"

#pragma pack(push, 1)

//
// Mouse protcol version 2.0 used in Server 2008 and newer.
//
#define HV_HID_VERSION_V2_0       { 0, 2 }

//
// HID descriptor.
//
typedef struct {
  UCHAR   Length;
  UCHAR   Type;
  USHORT  Version;
  UCHAR   CountryCode;
  UCHAR   NumDescriptors;
  UCHAR   HidDescriptorType;
  USHORT  HidDescriptorLength;
} HID_DESCRIPTOR, *PHID_DESCRIPTOR;

#define HID_DESCRIPTOR_TYPE_HID       0x21
#define HID_DESCRIPTOR_TYPE_REPORT    0x22

typedef struct {
  UCHAR   Size : 2;
#define HID_SHORT_ITEM_SIZE0    0
#define HID_SHORT_ITEM_SIZE1    1
#define HID_SHORT_ITEM_SIZE2    2
#define HID_SHORT_ITEM_SIZE4    3
  UCHAR   Type : 2;
#define HID_SHORT_ITEM_TYPE_MAIN    0
#define HID_SHORT_ITEM_TYPE_GLOBAL  1
#define HID_SHORT_ITEM_TYPE_LOCAL   2
#define HID_SHORT_ITEM_TYPE_RSVD    3
  UCHAR   Tag : 4;
#define HID_SHORT_ITEM_TAG_MAIN_INPUT             8
#define HID_SHORT_ITEM_TAG_MAIN_OUTPUT            9
#define HID_SHORT_ITEM_TAG_MAIN_COLLECTION        10
#define HID_SHORT_ITEM_TAG_MAIN_FEATURE           11
#define HID_SHORT_ITEM_TAG_MAIN_END_COLLECTION    12

#define HID_SHORT_ITEM_TAG_GLOBAL_USAGE_PAGE      0
#define HID_SHORT_ITEM_TAG_GLOBAL_LOGICAL_MIN     1
#define HID_SHORT_ITEM_TAG_GLOBAL_LOGICAL_MAX     2
#define HID_SHORT_ITEM_TAG_GLOBAL_PHYSICAL_MIN    3
#define HID_SHORT_ITEM_TAG_GLOBAL_PHYSICAL_MAX    4
#define HID_SHORT_ITEM_TAG_GLOBAL_UNIT_EXPONENT   5
#define HID_SHORT_ITEM_TAG_GLOBAL_UNIT            6
#define HID_SHORT_ITEM_TAG_GLOBAL_REPORT_SIZE     7
#define HID_SHORT_ITEM_TAG_GLOBAL_REPORT_ID       8
#define HID_SHORT_ITEM_TAG_GLOBAL_REPORT_COUNT    9
#define HID_SHORT_ITEM_TAG_GLOBAL_PUSH            10
#define HID_SHORT_ITEM_TAG_GLOBAL_POP             11

#define HID_SHORT_ITEM_TAG_LOCAL_USAGE            0
#define HID_SHORT_ITEM_TAG_LOCAL_USAGE_MIN        1
#define HID_SHORT_ITEM_TAG_LOCAL_USAGE_MAX        2
#define HID_SHORT_ITEM_TAG_LOCAL_DESG_INDEX       3
#define HID_SHORT_ITEM_TAG_LOCAL_DESG_MIN         4
#define HID_SHORT_ITEM_TAG_LOCAL_DESG_MAX         5
#define HID_SHORT_ITEM_TAG_LOCAL_STRING_INDEX     7
#define HID_SHORT_ITEM_TAG_LOCAL_STRING_MIN       8
#define HID_SHORT_ITEM_TAG_LOCAL_STRING_MAX       9
#define HID_SHORT_ITEM_TAG_LOCAL_DELIMITER        10
  UCHAR   Data[];
} HID_SHORT_ITEM, *PHID_SHORT_ITEM;

typedef struct {
  UCHAR Reserved;

  UCHAR DataSize;
  UCHAR Tag;
  UCHAR Data[];
} HID_LONG_ITEM, *PHID_LONG_ITEM;

#define HID_BUTTON_LEFT     BIT0
#define HID_BUTTON_RIGHT    BIT1
#define HID_BUTTON_MIDDLE   BIT2

//
// HID absolute input report.
//
typedef struct {
  // Bitmask indicating mouse button states.
  UCHAR   Buttons;
  // Absolute X coordinate.
  USHORT  X;
  // Absolute Y coordinate.
  USHORT  Y;
  // Vertical wheel position.
  CHAR    Wheel;
  // ?
  CHAR    Pan;
} HID_ABS_INPUT_REPORT, *PHID_ABS_INPUT_REPORT;

//
// HID pipe message types.
//
typedef enum {
  HvHidPipeMessageTypeInvalid   = 0,
  HvHidPipeMessageTypeData      = 1
} HV_HID_PIPE_MESSAGE_TYPE;

//
// HID message types.
//
typedef enum {
  HvHidMessageTypeProtocolRequest       = 0,
  HvHidMessageTypeProtocolResponse      = 1,
  HvHidMessageTypeInitialDeviceInfo     = 2,
  HvHidMessageTypeInitialDeviceInfoAck  = 3,
  HvHidMessageTypeInputReport           = 4
} HV_HID_MESSAGE_TYPE;

//
// HID device info.
//
typedef struct {
  ULONG   Length;
  USHORT  VendorId;
  USHORT  ProductId;
  USHORT  Version;
  USHORT  Reserved[11];
} HV_HID_DEVICE_INFO, *PHV_HID_DEVICE_INFO;

//
// HID version.
//
typedef struct {
  USHORT  Minor;
  USHORT  Major;
} HV_HID_VERSION;

//
// HID messages.
//
// Header
//
typedef struct {
  // Type of message.
  HV_HID_MESSAGE_TYPE Type;
  // Length of message.
  ULONG               Length;
} HV_HID_MESSAGE_HEADER, *PHV_HID_MESSAGE_HEADER;

//
// Protocol request.
//
typedef struct {
  HV_HID_MESSAGE_HEADER Header;

  // Version of protocol requested.
  HV_HID_VERSION  Version;
} HV_HID_MESSAGE_PROTOCOL_REQUEST, *PHV_HID_MESSAGE_PROTOCOL_REQUEST;

//
// Protocol response.
//
typedef struct {
  HV_HID_MESSAGE_HEADER Header;

  // Version of protocol requested.
  HV_HID_VERSION  Version;
  // Status code.
  UCHAR           Status;
  UCHAR           Reserved[3];
} HV_HID_MESSAGE_PROTOCOL_RESPONSE, *PHV_HID_MESSAGE_PROTOCOL_RESPONSE;

//
// Initial device info.
//
typedef struct {
  HV_HID_MESSAGE_HEADER Header;

  // Device info structure.
  HV_HID_DEVICE_INFO  Info;
  // HID descriptor.
  HID_DESCRIPTOR      HidDescriptor;
  // HID descriptor data.
  UCHAR               HidDescriptorData[];
} HV_HID_MESSAGE_INITIAL_DEVICE_INFO, *PHV_HID_MESSAGE_INITIAL_DEVICE_INFO;

//
// Initial device info acknowledgement.
//
typedef struct {
  HV_HID_MESSAGE_HEADER Header;

  UCHAR Reserved;
} HV_HID_MESSAGE_INITIAL_DEVICE_INFO_ACK, *PHV_HID_MESSAGE_INITIAL_DEVICE_INFO_ACK;

//
// Input report.
//
typedef struct {
  HV_HID_MESSAGE_HEADER Header;

  UCHAR Data[];
} HV_HID_MESSAGE_INPUT_REPORT, *PHV_HID_MESSAGE_INPUT_REPORT;

//
// HID pipe message header.
//
typedef struct {
  HV_HID_PIPE_MESSAGE_TYPE  Type;
  ULONG                     Length;
} HV_HID_PIPE_MESSAGE_HEADER, *PHV_HID_PIPE_MESSAGE_HEADER;

//
// HID outbound pipe message.
//
typedef struct {
  HV_HID_PIPE_MESSAGE_HEADER PipeHeader;

  union {
    HV_HID_MESSAGE_HEADER                   Header;
    HV_HID_MESSAGE_PROTOCOL_REQUEST         ProtocolRequest;
    HV_HID_MESSAGE_PROTOCOL_RESPONSE        ProtocolResponse;
    HV_HID_MESSAGE_INITIAL_DEVICE_INFO_ACK  DeviceInfoAck;
  };
} HV_HID_PIPE_OUT_MESSAGE, *PHV_HID_PIPE_OUT_MESSAGE;

//
// HID inbound pipe message.
//
typedef struct {
  HV_HID_PIPE_MESSAGE_HEADER PipeHeader;

  union {
    HV_HID_MESSAGE_HEADER                   Header;
    HV_HID_MESSAGE_PROTOCOL_REQUEST         ProtocolRequest;
    HV_HID_MESSAGE_PROTOCOL_RESPONSE        ProtocolResponse;
    HV_HID_MESSAGE_INITIAL_DEVICE_INFO      DeviceInfo;
    HV_HID_MESSAGE_INITIAL_DEVICE_INFO_ACK  DeviceInfoAck;
    HV_HID_MESSAGE_INPUT_REPORT             InputReport;
  };
} HV_HID_PIPE_IN_MESSAGE, *PHV_HID_PIPE_IN_MESSAGE;

#pragma pack(pop)

#endif
