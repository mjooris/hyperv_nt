//
// hyperv_disp.h
// Hyper-V display definitions
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_HYPERV_DISPLAY_
#define _HV_HYPERV_DISPLAY_

#pragma pack(push, 1)

#define HV_DISP_PCI_VENDOR_ID     0x1414
#define HV_DISP_PCI_DEVICE_ID     0x5353

#define HV_DISP_CURSOR_MAX_WIDTH            32
#define HV_DISP_CURSOR_MAX_HEIGHT           32
#define HV_DISP_CURSOR_ARGB_PIXEL_LENGTH    4
#define HV_DISP_CURSOR_BUF_MAX_LENGTH \
  (HV_DISP_CURSOR_MAX_WIDTH * HV_DISP_CURSOR_MAX_HEIGHT * HV_DISP_CURSOR_ARGB_PIXEL_LENGTH)

//
// Display protocol versions.
//
typedef ULONG HV_DISP_VERSION, *PHV_DISP_VERSION;
#define MAKE_HV_DISP_VERSION(major, minor)      ((((minor) << 16) & 0xFFFF0000) | ((major) & 0x0000FFFF))
#define GET_HV_DISP_VERSION_MAJOR(version)      ((version) & 0xFFFF)
#define GET_HV_DISP_VERSION_MINOR(version)      (((version) >> 16) & 0xFFFF)

// Windows Server 2008 and 2008 R2.
#define HV_DISP_VERSION_V3_0    MAKE_HV_DISP_VERSION(3, 0)
// Windows 8 / Server 2012, 8.1 / 2012 R2, and 10 / 2016
#define HV_DISP_VERSION_V3_2    MAKE_HV_DISP_VERSION(3, 2)
// Windows 10 v1809 / Server 2019 and newer
#define HV_DISP_VERSION_V3_5    MAKE_HV_DISP_VERSION(3, 5)

#define HV_DISP_BITS_PER_BYTE   8

//
// Display pipe message type.
//
typedef enum {
  HvDispPipeMsgTypeInvalid  = 0x0,
  HvDispPipeMsgTypeData     = 0x1
} HV_DISP_PIPE_MSG_TYPE;

//
// Pipe message header.
//
typedef struct {
  // Message type.
  HV_DISP_PIPE_MSG_TYPE Type;
  // Message length excluding this header.
  ULONG                 Length;
} HV_DISP_PIPE_MSG_HEADER, *PHV_DISP_PIPE_MSG_HEADER;

//
// Display message types.
//
typedef enum {
  HvDispMsgTypeError                    = 0x0,
  HvDispMsgTypeVersionRequest           = 0x1,
  HvDispMsgTypeVersionResponse          = 0x2,
  HvDispMsgTypeSetVramLocation          = 0x3,
  HvDispMsgTypeSetVramLocationResponse  = 0x4,
  HvDispMsgTypeSetResolution            = 0x5,
  HvDispMsgTypeSetResolutionResponse    = 0x6,
  HvDispMsgTypeSetCursorPosition        = 0x7,
  HvDispMsgTypeSetCursorShape           = 0x8,
  HvDispMsgTypeFeatureChange            = 0x9,
  HvDispMsgTypeUpdateScreenImage        = 0xA,
  HvDispMsgTypeMax
} HV_DISP_MSG_TYPE;

//
// Display message header.
//
typedef struct {
  // Pipe header.
  HV_DISP_PIPE_MSG_HEADER Pipe;

  // Message type.
  HV_DISP_MSG_TYPE  Type;
  // Length of this header and message body.
  ULONG             Length;
} HV_DISP_MSG_HEADER, *PHV_DISP_MSG_HEADER;

//
// Version request message.
// Sent to Hyper-V indicating the version supported by the guest.
//
typedef struct {
  // Message header.
  HV_DISP_MSG_HEADER Header;

  // Protocol version supported.
  HV_DISP_VERSION Version;
} HV_DISP_MSG_VERSION_REQUEST, *PHV_DISP_MSG_VERSION_REQUEST;

//
// Version response message.
// Sent from Hyper-V indicating the version supported by the host.
//
typedef struct {
  // Message header.
  HV_DISP_MSG_HEADER Header;

  // Host protocol version.
  HV_DISP_VERSION Version;
  // Guest version sent was accepted.
  UCHAR           Accepted;
  // Maximum display outputs supported.
  UCHAR           MaxDisplayOutputs;
} HV_DISP_MSG_VERSION_RESPONSE, *PHV_DISP_MSG_VERSION_RESPONSE;

//
// Set VRAM location message.
// Sent to Hyper-V indicating the location of the graphics memory.
//
typedef struct {
  // Message header.
  HV_DISP_MSG_HEADER Header;

  // Driver-specified context.
  ULARGE_INTEGER  Context;
  // Set to 1, indicating a memory location was specified.
  UCHAR           IsVramGpaSpecified;
  // Physical memory location to use as graphics memory.
  ULARGE_INTEGER  VramGpa;
} HV_DISP_MSG_SET_VRAM_LOCATION, *PHV_DISP_MSG_SET_VRAM_LOCATION;

//
// Set VRAM location response message.
// Sent from Hyper-V after the graphics memory location has been set.
//
typedef struct {
  // Message header.
  HV_DISP_MSG_HEADER Header;

  // Driver-specified context.
  ULARGE_INTEGER  Context;
} HV_DISP_MSG_SET_VRAM_LOCATION_RESPONSE, *PHV_DISP_MSG_SET_VRAM_LOCATION_RESPONSE;


typedef struct {
  // Display output should be active.
  UCHAR Active;
  // Offset into graphics memory.
  ULONG MemoryOffset;
  // Display depth in bits.
  // Server 2008/2008 R2 support 16-bit only
  // Server 2012 and newer support 16-bit and 32-bit only.
  UCHAR BitsPerPixel;
  // Display width in pixels.
  ULONG Width;
  // Display height in pixels.
  ULONG Height;
  // Screen pitch in bytes.
  ULONG Pitch;
} HV_DISP_RESOLUTION, *PHV_DISP_RESOLUTION;

//
// Display resolution change message.
// Sent to Hyper-V indicating a new display resolution to be set.
//
typedef struct {
  // Message header.
  HV_DISP_MSG_HEADER Header;

  // Driver-specified context.
  ULARGE_INTEGER      Context;
  // Number of display outputs (always 1 for this driver).
  UCHAR               NumOutputs;
  // Array of display resolutions to set, per-output (always 1 for this driver).
  HV_DISP_RESOLUTION  Resolution;
} HV_DISP_MSG_SET_RESOLUTION, *PHV_DISP_MSG_SET_RESOLUTION;

//
// Display resolution change response message.
// Sent from Hyper-V after a new display resolution has been set.
//
typedef struct {
  // Message header.
  HV_DISP_MSG_HEADER Header;

  // Driver-specified context.
  ULARGE_INTEGER  Context;
} HV_DISP_MSG_SET_RESOLUTION_RESPONSE, *PHV_DISP_MSG_SET_RESOLUTION_RESPONSE;

//
// Set cursor position message.
// Sent to Hyper-V indicating a new cursor position.
//
typedef struct {
  // Message header.
  HV_DISP_MSG_HEADER Header;

  // Cursor is visible if 1.
  UCHAR Visible;
  // Display output index (always 0 for this driver).
  UCHAR OutputIndex;
  // Cursor X coordinate.
  LONG  X;
  // Cursor Y coordinate.
  LONG  Y;
} HV_DISP_MSG_SET_CURSOR_POSITION, *PHV_DISP_MSG_SET_CURSOR_POSITION;

#define HV_CURSOR_FORMAT_MONOCHROME   0
#define HV_CURSOR_FORMAT_ARGB         1

//
// Set cursor shape message.
// Sent to Hyper-V indicating a new cursor shape image.
//
typedef struct {
  // Message header.
  HV_DISP_MSG_HEADER Header;

  // Unknown
  UCHAR PartIndex;
  // 0 = Pixels are in monochrome AND/XOR mask format (see NT DDK). Cursor data length should be 4 bytes * (height * 2).
  // 1 = Pixels are in 32-bit ARGB format.
  UCHAR Format;
  // Width of cursor in pixels.
  ULONG Width;
  // Height of cursor in pixels.
  ULONG Height;
  // Hotpoint in pixels for X coordinate.
  ULONG HotX;
  // Hotpoint in pixels for Y coordinate.
  ULONG HotY;
  // Cursor bitmap (ARGB) or masking (monochrome) data.
  UCHAR Data[];
} HV_DISP_MSG_SET_CURSOR_SHAPE, *PHV_DISP_MSG_SET_CURSOR_SHAPE;

//
// Feature change message.
// Sent from Hyper-V indicating feature changes.
//
typedef struct {
  // Message header.
  HV_DISP_MSG_HEADER Header;

  // Screen data needs to be update.
  UCHAR ScreenUpdateRequested;
  // Cursor position needs to be updated.
  UCHAR CursorPositionRequested;
  // Cursor shape needs to be updated.
  UCHAR CursorShapeRequested;
  // Screen resolution needs to be updated.
  UCHAR ScreenResolutionRequested;
} HV_DISP_MSG_FEATURE_CHANGE, *PHV_DISP_MSG_FEATURE_CHANGE;

//
// Screen area rectangle.
//
typedef struct {
  // Top left corner X.
  LONG X1;
  // Top left corner Y.
  LONG Y1;
  // Bottom right corner X.
  LONG X2;
  // Bottom right corner Y.
  LONG Y2;
} HV_DISP_RECT, *PHV_DISP_RECT;

//
// Feature change message.
// Sent to Hyper-V to refresh the specified area of the screen.
//
typedef struct {
  // Message header.
  HV_DISP_MSG_HEADER Header;

  // Display output index (always 0 for this driver).
  UCHAR         OutputIndex;
  // Number of rectangles to update.
  UCHAR         RectCount;
  // Array of rectangles to update.
  HV_DISP_RECT  Rects[1];
} HV_DISP_MSG_UPDATE_SCREEN_IMAGE, *PHV_DISP_MSG_UPDATE_SCREEN_IMAGE;

//
// Hyper-V display message.
//
typedef union {
  HV_DISP_MSG_HEADER                        Header;
  HV_DISP_MSG_VERSION_REQUEST               VersionRequest;
  HV_DISP_MSG_VERSION_RESPONSE              VersionResponse;
  HV_DISP_MSG_SET_VRAM_LOCATION             SetVramLocation;
  HV_DISP_MSG_SET_VRAM_LOCATION_RESPONSE    SetVramLocationResponse;
  HV_DISP_MSG_SET_RESOLUTION                SetResolution;
  HV_DISP_MSG_SET_RESOLUTION_RESPONSE       SetResolutionResponse;
  HV_DISP_MSG_SET_CURSOR_POSITION           SetCursorPosition;
  HV_DISP_MSG_SET_CURSOR_SHAPE              SetCursorShape;
  HV_DISP_MSG_FEATURE_CHANGE                FeatureChange;
  HV_DISP_MSG_UPDATE_SCREEN_IMAGE           UpdateScreenImage;
} HV_DISP_MSG, *PHV_DISP_MSG;

#pragma pack(pop)

#endif
