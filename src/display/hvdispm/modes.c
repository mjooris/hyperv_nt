//
// modes.c
// Hyper-V display miniport driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvdispm.h"

//
// Supported display modes.
//
HV_DISPLAY_MODE gHvDisplayModes[] = {
  { 640,  480,  16 },
  { 800,  600,  16 },
  { 1024, 768,  16 },
  { 1152, 864,  16 },
  { 1280, 720,  16 },
  { 1280, 800,  16 },
  { 1280, 1024, 16 },
  { 1366, 768,  16 },
  { 1440, 900,  16 },
  { 1600, 900,  16 },
  { 1600, 1200, 16 },
  { 1680, 1050, 16 },
  { 1920, 1080, 16 },
  { 640,  480,  32 },
  { 800,  600,  32 },
  { 1024, 768,  32 },
  { 1152, 864,  32 },
  { 1280, 720,  32 },
  { 1280, 800,  32 },
  { 1280, 1024, 32 },
  { 1366, 768,  32 },
  { 1440, 900,  32 },
  { 1600, 900,  32 },
  { 1600, 1200, 32 },
  { 1680, 1050, 32 },
  { 1920, 1080, 32 }
};

//
// Number of display modes.
//
ULONG gHvDisplayModeCount = ARRSIZE(gHvDisplayModes);

ULONG
HvpDispMGetModeMask(
  IN UCHAR            BitsPerPixel,
  IN HV_COLOR_CHANNEL Channel
  )
{
  switch (BitsPerPixel) {
    case 32:
      // 8 bits per channel for 32-bit mode.
      return 0x00FF0000 >> (Channel * 8);

    case 16:
      // 5 bits for red and green channels, but 6 for blue.
      switch (Channel) {
        case HvColorRed:
          return 0x0000F800;
        case HvColorGreen:
          return 0x000007E0;
        case HvColorBlue:
          return 0x0000001F;
      }
      break;

    default:
      break;
  }

  return 0;
}

VOID
HvpDispMFillModeInformation(
  IN PVIDEO_MODE_INFORMATION  ModeInfo,
  IN PHV_DISPLAY_MODE         DisplayMode,
  IN ULONG                    Index
  )
{
  //
  // Fill out the mode information.
  //
  ModeInfo->Length          = sizeof (*ModeInfo);
  ModeInfo->ModeIndex       = Index;
  ModeInfo->VisScreenWidth  = DisplayMode->Width;
  ModeInfo->VisScreenHeight = DisplayMode->Height;
  ModeInfo->ScreenStride    = DisplayMode->Width * (DisplayMode->BitsPerPixel / HV_DISP_BITS_PER_BYTE);

  ModeInfo->NumberOfPlanes  = 1;
  ModeInfo->BitsPerPlane    = DisplayMode->BitsPerPixel;
  // Lock to 60hz, refresh rate is irrelevant.
  ModeInfo->Frequency       = 60;

  ModeInfo->XMillimeter     = 320;
  ModeInfo->YMillimeter     = ModeInfo->XMillimeter * DisplayMode->Height / DisplayMode->Width;

  ModeInfo->NumberRedBits   = 8;
  ModeInfo->NumberGreenBits = 8;
  ModeInfo->NumberBlueBits  = 8;

  ModeInfo->RedMask   = HvpDispMGetModeMask(DisplayMode->BitsPerPixel, HvColorRed);
  ModeInfo->GreenMask = HvpDispMGetModeMask(DisplayMode->BitsPerPixel, HvColorGreen);
  ModeInfo->BlueMask  = HvpDispMGetModeMask(DisplayMode->BitsPerPixel, HvColorBlue);

  ModeInfo->AttributeFlags  = VIDEO_MODE_GRAPHICS | VIDEO_MODE_COLOR;

  ModeInfo->VideoMemoryBitmapWidth       = 0;
  ModeInfo->VideoMemoryBitmapHeight      = 0;
  ModeInfo->DriverSpecificAttributeFlags = 0;
}
