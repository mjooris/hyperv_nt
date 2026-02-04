//
// hid_regs.h
// Hyper-V HID definitions
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_HID_REGS_
#define _HV_HID_REGS_

#include "vmbus.h"

#pragma pack(push, 1)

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
  UCHAR   Wheel;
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
typedef ULONG HV_HID_VERSION, *PHV_HID_VERSION;
#define MAKE_HID_VERSION(major, minor)    ((((major) << 16) & 0xFFFF0000) | ((minor) & 0x0000FFFF))
#define GET_HID_VERSION_MAJOR(version)    (((version) >> 16) & 0xFFFF)
#define GET_HID_VERSION_MINOR(version)    ((version) & 0xFFFF)

//
// Mouse protocol version 2.0 used in Server 2008 and newer.
//
#define HV_HID_VERSION_V2_0       MAKE_HID_VERSION(2, 0)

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
