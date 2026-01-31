//
// hvdispm.h
// Hyper-V display miniport driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_DISPLAY_
#define _HV_DISPLAY_

#include <miniport.h>
#include <ntddvdeo.h>
#include <video.h>
#include <devioctl.h>
#include <dderror.h>

#include "miniport_compat.h"

#include "hvdrv.h"
#include "vmbus.h"
#include "hyperv_disp.h"

#define HV_DISPLAY_ADAPTER_NAME   L"Hyper-V Display Adapter"
#define HV_DISPLAY_CHIP_TYPE      L"Hyper-V Display Adapter"
#define HV_DISPLAY_DAC_TYPE       L"None"

#define HV_DISPLAY_RING_SIZE      (16 * HV_PAGE_SIZE)
#define HV_DISPLAY_BUFFER_SIZE    HV_PAGE_SIZE
#define HV_DISPLAY_TRANS_ID       0x46495348
#define HV_DISPLAY_TIMEOUT        10000
#define HV_DISPLAY_REFRESH_MS     16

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
  // Framebuffer virtual address.
  PVOID             FramebufferPtr;
  // Slot number.
  ULONG             SlotNumber;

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
  PHV_DISP_MSG_SET_CURSOR_SHAPE SetCursorShapeMsg;

  // Display refresh timer.
  HV_TIMER          RefreshTimer;
} HV_DISPLAY_DATA, *PHV_DISPLAY_DATA;

extern HV_DISPLAY_MODE gHvDisplayModes[];
extern ULONG gHvDisplayModeCount;

//
// Debugging.
//
#if DBG
#define HvDispDbgPrint(level, fmt, ...) { VideoPortDebugPrint(level, __FUNCTION__ "(): " fmt "\n", ##__VA_ARGS__); }
#else
#define HvDispDbgPrint(level, fmt, ...)
#endif

VOID
HvpDispChannelCallback(
  IN HV_HANDLE        ChannelHandle,
  IN PHV_DISPLAY_DATA HvDispData
  );

VOID
HvpDispRefreshTimerCallback(
  IN PHV_DISPLAY_DATA HvDispData
  );

BOOLEAN
HvpDispSendVersion(
  IN PHV_DISPLAY_DATA HvDispData
  );

BOOLEAN
HvpDispSetGraphicsMemory(
  IN PHV_DISPLAY_DATA HvDispData
  );

BOOLEAN
HvpDispSetScreenResolution(
  IN PHV_DISPLAY_DATA HvDispData,
  IN ULONG            Index
  );

BOOLEAN
HvpDispSetCursorPosition(
  IN PHV_DISPLAY_DATA         HvDispData,
  IN PVIDEO_POINTER_POSITION  PointerPosition,
  IN BOOLEAN                  ShowPointer
  );

BOOLEAN
HvpDispSetCursorShape(
  IN PHV_DISPLAY_DATA           HvDispData,
  IN PVIDEO_POINTER_ATTRIBUTES  PointerAttributes
  );

BOOLEAN
HvpDispUpdateImageData(
  IN PHV_DISPLAY_DATA HvDispData
  );

ULONG
HvpDispMGetModeMask(
  IN UCHAR            BitsPerPixel,
  IN HV_COLOR_CHANNEL Channel
  );

VOID
HvpDispFillModeInformation(
  IN PVIDEO_MODE_INFORMATION  ModeInfo,
  IN PHV_DISPLAY_MODE         DisplayMode,
  IN ULONG                    Index
  );

#endif
