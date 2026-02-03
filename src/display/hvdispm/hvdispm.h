//
// hvdispm.h
// Hyper-V display miniport driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_DISPLAY_M_
#define _HV_DISPLAY_M_

#include <miniport.h>
#include <ntddvdeo.h>
#include <video.h>
#include <devioctl.h>
#include <dderror.h>

#include "miniport_compat.h"

#include "hvdrv.h"
#include "vmbus.h"
#include "display_regs.h"

//
// Debug print function.
//
#if DBG
extern ULONG gDisplayDebugLevel;
#define HvDebugPrint(level, fmt, ...) { \
  if (level <= gDisplayDebugLevel) { DbgPrint(__FUNCTION__ "(): " fmt "\n", ##__VA_ARGS__); } \
}
#else
#define HvDebugPrint(level, fmt, ...)
#endif

#define HV_DISPLAY_ADAPTER_NAME   L"Hyper-V Display Adapter"
#define HV_DISPLAY_CHIP_TYPE      L"Hyper-V Display Adapter"
#define HV_DISPLAY_DAC_TYPE       L"None"

#define HV_DISPLAY_RING_SIZE      (16 * HV_PAGE_SIZE)
#define HV_DISPLAY_BUFFER_SIZE    HV_PAGE_SIZE
#define HV_DISPLAY_TRANS_ID       0x46495348
#define HV_DISPLAY_TIMEOUT        10000
#define HV_DISPLAY_REFRESH_MS     16

// 16MB framebuffer
#define HV_DISPLAY_VRAM_LENGTH    0x1000000

//
// Color channel.
//
typedef enum {
  HvColorRed,
  HvColorGreen,
  HvColorBlue
} HV_COLOR_CHANNEL;

//
// Display mode.
//
typedef struct {
  // Display width in pixels.
  ULONG Width;
  // Display height in pixels.
  ULONG Height;
  // Bits per pixel.
  UCHAR BitsPerPixel;
} HV_DISPLAY_MODE, *PHV_DISPLAY_MODE;

//
// Display driver state data.
//
typedef struct {
  // Pointer to parent VMBus device object.
  PDEVICE_OBJECT  VmbusDeviceObject;
  // VMBus channel handle.
  HV_HANDLE       ChannelHandle;
  // Display is ready.
  BOOLEAN         DisplayReady;

  // Framebuffer location.
  PHYSICAL_ADDRESS  FramebufferAddress;
  // Framebuffer length.
  ULONG             FramebufferLength;

  // Packet buffer.
  PVOID           PacketBuffer;
  // Packet buffer length.
  ULONG           PacketBufferLength;

  // Version response event.
  HV_EVENT          VersionEvent;
  // Version accepted.
  BOOLEAN           VersionAccepted;
  // VRAM response event.
  HV_EVENT          VramEvent;
  // VRAM response is correct.
  BOOLEAN           VramAccepted;

  // Current mode index.
  ULONG             CurrentMode;

  // Last pointer position.
  VIDEO_POINTER_POSITION        LastPointerPos;
  // Last pointer visibility.
  BOOLEAN                       LastPointerVisible;
  // Cursor shape message.
  PHV_DISP_MSG_SET_CURSOR_SHAPE SetCursorShapeMsg;

  // Display refresh timer.
  HV_TIMER          RefreshTimer;
} HV_DISPLAY_DATA, *PHV_DISPLAY_DATA;

extern HV_DISPLAY_MODE gHvDisplayModes[];
extern ULONG gHvDisplayModeCount;

//
// Hyper-V driver interface functions.
//

VOID
HvpDispmChannelCallback(
  IN HV_HANDLE        ChannelHandle,
  IN PHV_DISPLAY_DATA HvDispData
  );

VOID
HvpDispmRefreshTimerCallback(
  IN PHV_DISPLAY_DATA HvDispData
  );

BOOLEAN
HvpDispmSendVersion(
  IN PHV_DISPLAY_DATA HvDispData
  );

BOOLEAN
HvpDispmSetGraphicsMemory(
  IN PHV_DISPLAY_DATA HvDispData
  );

BOOLEAN
HvpDispmSetScreenResolution(
  IN PHV_DISPLAY_DATA HvDispData,
  IN ULONG            Index
  );

BOOLEAN
HvpDispmSetCursorPosition(
  IN PHV_DISPLAY_DATA         HvDispData,
  IN PVIDEO_POINTER_POSITION  PointerPosition,
  IN BOOLEAN                  ShowPointer
  );

BOOLEAN
HvpDispmSetCursorShape(
  IN PHV_DISPLAY_DATA           HvDispData,
  IN PVIDEO_POINTER_ATTRIBUTES  PointerAttributes
  );

BOOLEAN
HvpDispmUpdateImageData(
  IN PHV_DISPLAY_DATA HvDispData
  );

//
// Display mode functions.
//

ULONG
HvpDispmGetModeMask(
  IN UCHAR            BitsPerPixel,
  IN HV_COLOR_CHANNEL Channel
  );

VOID
HvpDispmFillModeInformation(
  IN PVIDEO_MODE_INFORMATION  ModeInfo,
  IN PHV_DISPLAY_MODE         DisplayMode,
  IN ULONG                    Index
  );

//
// Miniport functions.
//

VP_STATUS
HvDispmFindAdapter(
  IN PVOID                    HwDeviceExtension,
  IN PVOID                    HwContext,
  IN PWSTR                    ArgumentString,
  IN PVIDEO_PORT_CONFIG_INFO  ConfigInfo,
  IN PUCHAR                   Again
  );

BOOLEAN
HvDispmInitialize(
  IN PVOID HwDeviceExtension
  );

BOOLEAN
HvDispmStartIO(
  IN PVOID                  HwDeviceExtension,
  IN PVIDEO_REQUEST_PACKET  RequestPacket
  );

BOOLEAN
HvDispmResetHw(
  IN PVOID HwDeviceExtension,
  IN ULONG Columns,
  IN ULONG Rows
  );

#endif
