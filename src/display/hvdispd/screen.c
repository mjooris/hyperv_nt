//
// screen.c
// Hyper-V display driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvdispd.h"

#define SYSTM_LOGFONT {16,7,0,0,700,0,0,0,ANSI_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,DEFAULT_QUALITY,VARIABLE_PITCH | FF_DONTCARE,L"System"}
#define HELVE_LOGFONT {12,9,0,0,400,0,0,0,ANSI_CHARSET,OUT_DEFAULT_PRECIS,CLIP_STROKE_PRECIS,PROOF_QUALITY,VARIABLE_PITCH | FF_DONTCARE,L"MS Sans Serif"}
#define COURI_LOGFONT {12,9,0,0,400,0,0,0,ANSI_CHARSET,OUT_DEFAULT_PRECIS,CLIP_STROKE_PRECIS,PROOF_QUALITY,FIXED_PITCH | FF_DONTCARE, L"Courier"}

const DEVINFO mHvDispDrvDevInfo = {
  (GCAPS_OPAQUERECT | GCAPS_MONO_DITHER),
  SYSTM_LOGFONT,
  HELVE_LOGFONT,
  COURI_LOGFONT,
  0,
  0,
  8,
  8,
  0
};

ULONG
HvpDispDrvGetAvailableModes(
  IN  HANDLE                    DriverHandle,
  OUT PVIDEO_MODE_INFORMATION   *ModeInfo,
  OUT ULONG                     *ModeInfoLength
  )
{
  VIDEO_NUM_MODES         modes;
  DWORD                   returnedLength;
  PVIDEO_MODE_INFORMATION modePtr;
  DWORD                   result;

  //
  // Get the number of modes supported from the miniport driver.
  //
  result = EngDeviceIoControl(
    DriverHandle,
    IOCTL_VIDEO_QUERY_NUM_AVAIL_MODES,
    NULL,
    0,
    &modes,
    sizeof (modes),
    &returnedLength
  );
  if (result != 0) {
    HvDispDrvDbgPrint(0, "Failed to get number of available modes (0x%X)", result);
    return 0;
  }

  //
  // Allocate a buffer for the mode information.
  //
  *ModeInfoLength = modes.ModeInformationLength;
  *ModeInfo       = (PVIDEO_MODE_INFORMATION) EngAllocMem(0, modes.NumModes * modes.ModeInformationLength, ALLOC_TAG);
  if (*ModeInfo == NULL) {
    HvDispDrvDbgPrint(0, "Failed to allocate mode information");
    return 0;
  }

  //
  // Get the available modes from the miniport driver.
  //
  result = EngDeviceIoControl(
    DriverHandle,
    IOCTL_VIDEO_QUERY_AVAIL_MODES,
    NULL,
    0,
    *ModeInfo,
    modes.NumModes * modes.ModeInformationLength,
    &returnedLength
  );
  if (result != 0) {
    HvDispDrvDbgPrint(0, "Failed to get available modes (0x%X)", result);

    EngFreeMem(*ModeInfo);
    *ModeInfo = NULL;
    return 0;
  }

  //
  // Check and remove any invalid graphics modes. Length will be set to zero for future checking by this driver.
  // Only support one plane graphics modes of 8bpp, 16bpp, 24bpp, or 32bpp.
  //
  modePtr = *ModeInfo;
  for (ULONG i = 0; i < modes.NumModes; i++) {
    if ((modePtr->NumberOfPlanes != 1) ||
      ((modePtr->AttributeFlags & VIDEO_MODE_GRAPHICS) == 0) ||
      ((modePtr->BitsPerPlane != 8) &&
      (modePtr->BitsPerPlane != 16) &&
      (modePtr->BitsPerPlane != 24) &&
      (modePtr->BitsPerPlane != 32))) {
      modePtr->Length = 0;
    }

    modePtr = (PVIDEO_MODE_INFORMATION) (((PUCHAR) modePtr) + modes.ModeInformationLength);
  }

  return modes.NumModes;
}

BOOL
HvpDispDrvInitSurface(
  IN PHV_DISP_PDEV  HvDispPdev,
  IN BOOL           MapMemory
  )
{
  VIDEO_MEMORY              videoMemory;
  VIDEO_MEMORY_INFORMATION  videoMemoryInfo;
  ULONG                     maxPtrWidth;
  ULONG                     maxPtrHeight;
  DWORD                     returnedLength;
  DWORD                     result;

  //
  // Set the current display mode on the miniport driver.
  //
  result = EngDeviceIoControl(
    HvDispPdev->DriverHandle,
    IOCTL_VIDEO_SET_CURRENT_MODE,
    &HvDispPdev->CurrentModeIndex,
    sizeof (HvDispPdev->CurrentModeIndex),
    NULL,
    0,
    &returnedLength
  );
  if (result != 0) {
    HvDispDrvDbgPrint(0, "Failed to set mode index %u (0x%X)", HvDispPdev->CurrentModeIndex, result);
    return FALSE;
  }

  //
  // Map the memory if requested.
  //
  if (MapMemory) {
    videoMemory.RequestedVirtualAddress = NULL;\

    result = EngDeviceIoControl(
      HvDispPdev->DriverHandle,
      IOCTL_VIDEO_MAP_VIDEO_MEMORY,
      &videoMemory,
      sizeof (videoMemory),
      &videoMemoryInfo,
      sizeof (videoMemoryInfo),
      &returnedLength
    );
    if (result != 0) {
      HvDispDrvDbgPrint(0, "Failed to map video memory (0x%X)", result);
      return FALSE;
    }

    HvDispPdev->FramebufferBase   = videoMemoryInfo.FrameBufferBase;
    HvDispPdev->FramebufferLength = videoMemoryInfo.VideoRamLength;
    if (videoMemoryInfo.FrameBufferBase != videoMemoryInfo.VideoRamBase) {
      HvDispDrvDbgPrint(0, "Invalid framebuffer base");
      return FALSE;
    }
    HvDispDrvDbgPrint(1, "Mapped video memory to 0x%X", HvDispPdev->FramebufferBase);

    //
    // Allocate pointer buffer.
    // Color pointers require a larger buffer, monochrome pointers only require space for two masks.
    // Just allocate a 32-bit pixel depth to account for any color pointer.
    //
    maxPtrHeight = HvDispPdev->PointerCaps.MaxHeight;
    if (HvDispPdev->PointerCaps.Flags & VIDEO_MODE_COLOR_POINTER) {
      maxPtrWidth = HvDispPdev->PointerCaps.MaxWidth * sizeof (DWORD);
    } else {
      maxPtrWidth = (HvDispPdev->PointerCaps.MaxWidth + 7) / 8;
    }

    HvDispPdev->PointerAttrsLength = sizeof (*HvDispPdev->PointerAttrs) + ((sizeof (UCHAR) * maxPtrWidth * maxPtrHeight) * 2);
    HvDispPdev->PointerAttrs = (PVIDEO_POINTER_ATTRIBUTES) EngAllocMem(0, HvDispPdev->PointerAttrsLength, ALLOC_TAG);
    if (HvDispPdev->PointerAttrs == NULL) {
      HvDispDrvDbgPrint(0, "Failed to allocate pointer buffer");
      return FALSE;
    }
  }

  return TRUE;
}

VOID
HvpDispDrvDeleteSurface(
  IN PHV_DISP_PDEV  HvDispPdev
  )
{
  VIDEO_MEMORY              videoMemory;
  DWORD                     returnedLength;
  DWORD                     result;

  videoMemory.RequestedVirtualAddress = HvDispPdev->FramebufferBase;
  result = EngDeviceIoControl(
    HvDispPdev->DriverHandle,
    IOCTL_VIDEO_UNMAP_VIDEO_MEMORY,
    &videoMemory,
    sizeof (videoMemory),
    NULL,
    0,
    &returnedLength
  );
  if (result != 0) {
    HvDispDrvDbgPrint(0, "Failed to unmap video memory (0x%X)", result);
  }
}

BOOL
HvpDispDrvInit(
  IN  PHV_DISP_PDEV HvDispPdev,
  IN  PDEVMODEW     DevMode,
  OUT GDIINFO       *GdiInfo,
  OUT DEVINFO       *DevInfo
  )
{
  ULONG                     numModes;
  PVIDEO_MODE_INFORMATION   modeInfo;
  PVIDEO_MODE_INFORMATION   modeMatch;
  PVIDEO_MODE_INFORMATION   modePtr;
  ULONG                     modeInfoLength;
  BOOL                      useDefaultMode;

  //
  // Get the modes from the miniport driver.
  //
  numModes = HvpDispDrvGetAvailableModes(HvDispPdev->DriverHandle, &modeInfo, &modeInfoLength);
  if (numModes == 0) {
    return FALSE;
  }

  //
  // Attempt to match requested mode with a supported one.
  //
  if ((DevMode->dmPelsWidth == 0) && (DevMode->dmPelsHeight == 0) && (DevMode->dmBitsPerPel == 0) && (DevMode->dmDisplayFrequency == 0)) {
    useDefaultMode = TRUE;
    HvDispDrvDbgPrint(1, "Using default mode");
  } else {
    useDefaultMode = FALSE;
    HvDispDrvDbgPrint(1, "Using mode: %ux%ux%u", DevMode->dmPelsWidth, DevMode->dmPelsHeight, DevMode->dmBitsPerPel);
  }

  modeMatch = NULL;
  modePtr   = modeInfo;
  for (ULONG i = 0; i < numModes; i++) {
    if (modePtr->Length != 0) {
      if (useDefaultMode ||
        ((modePtr->VisScreenWidth == DevMode->dmPelsWidth) && (modePtr->VisScreenHeight == DevMode->dmPelsHeight) &&
        (modePtr->BitsPerPlane == DevMode->dmBitsPerPel) && (modePtr->Frequency == DevMode->dmDisplayFrequency))) {
        modeMatch = modePtr;
        break;
      }
    }

    modePtr = (PVIDEO_MODE_INFORMATION) (((PUCHAR) modePtr) + modeInfoLength);
  }

  if (modeMatch == NULL) {
    HvDispDrvDbgPrint(0, "Failed to match requested display mode");
    EngFreeMem(modeInfo);
    return FALSE;
  }
  HvDispDrvDbgPrint(1, "Matched mode: %ux%ux%u", modePtr->VisScreenWidth, modePtr->VisScreenHeight, modePtr->BitsPerPlane);

  //
  // Store current mode info.
  //
  HvDispPdev->CurrentModeIndex    = modeMatch->ModeIndex;
  HvDispPdev->CurrentWidth        = modeMatch->VisScreenWidth;
  HvDispPdev->CurrentHeight       = modeMatch->VisScreenHeight;
  HvDispPdev->CurrentBitsPerPixel = modeMatch->BitsPerPlane;
  HvDispPdev->CurrentStride       = modeMatch->ScreenStride;
  HvDispPdev->CurrentRedMask      = modeMatch->RedMask;
  HvDispPdev->CurrentBlueMask     = modeMatch->BlueMask;
  HvDispPdev->CurrentGreenMask    = modeMatch->GreenMask;

  //
  // Populate the GDI information with the mode info.
  //
  GdiInfo->ulVersion          = GDI_DRIVER_VERSION;
  GdiInfo->ulTechnology       = DT_RASDISPLAY;

  GdiInfo->ulHorzSize         = modeMatch->XMillimeter;
  GdiInfo->ulVertSize         = modeMatch->YMillimeter;
  GdiInfo->ulHorzRes          = HvDispPdev->CurrentWidth;
  GdiInfo->ulVertRes          = HvDispPdev->CurrentHeight;
  GdiInfo->ulPanningHorzRes   = HvDispPdev->CurrentWidth;
  GdiInfo->ulPanningVertRes   = HvDispPdev->CurrentHeight;
  GdiInfo->cBitsPixel         = HvDispPdev->CurrentBitsPerPixel;
  GdiInfo->cPlanes            = modeInfo->NumberOfPlanes;
  GdiInfo->ulVRefresh         = modeInfo->Frequency;
  GdiInfo->ulBltAlignment     = 1;

  GdiInfo->ulLogPixelsX       = DevMode->dmLogPixels;
  GdiInfo->ulLogPixelsY       = DevMode->dmLogPixels;
  GdiInfo->flTextCaps         = TC_RA_ABLE;
  GdiInfo->flRaster           = 0;

  GdiInfo->ulDACRed           = modeMatch->NumberRedBits;
  GdiInfo->ulDACGreen         = modeMatch->NumberGreenBits;
  GdiInfo->ulDACBlue          = modeMatch->NumberBlueBits;

  GdiInfo->ulAspectX          = 0x24;
  GdiInfo->ulAspectY          = 0x24;
  GdiInfo->ulAspectXY         = 0x33;

  GdiInfo->xStyleStep         = 1;
  GdiInfo->yStyleStep         = 1;
  GdiInfo->denStyleStep       = 3;

  GdiInfo->ptlPhysOffset.x    = 0;
  GdiInfo->ptlPhysOffset.y    = 0;
  GdiInfo->szlPhysSize.cx     = 0;
  GdiInfo->szlPhysSize.cy     = 0;

  //
  // Store GDI color info.
  //
  GdiInfo->ciDevice.Red.x             = 6700;
  GdiInfo->ciDevice.Red.y             = 3300;
  GdiInfo->ciDevice.Red.Y             = 0;
  GdiInfo->ciDevice.Green.x           = 2100;
  GdiInfo->ciDevice.Green.y           = 7100;
  GdiInfo->ciDevice.Green.Y           = 0;
  GdiInfo->ciDevice.Blue.x            = 1400;
  GdiInfo->ciDevice.Blue.y            = 800;
  GdiInfo->ciDevice.Blue.Y            = 0;
  GdiInfo->ciDevice.AlignmentWhite.x  = 3127;
  GdiInfo->ciDevice.AlignmentWhite.y  = 3290;
  GdiInfo->ciDevice.AlignmentWhite.Y  = 0;
  GdiInfo->ciDevice.RedGamma          = 20000;
  GdiInfo->ciDevice.GreenGamma        = 20000;
  GdiInfo->ciDevice.BlueGamma         = 20000;

  GdiInfo->ciDevice.Cyan.x      = 0;
  GdiInfo->ciDevice.Cyan.y      = 0;
  GdiInfo->ciDevice.Cyan.Y      = 0;
  GdiInfo->ciDevice.Magenta.x   = 0;
  GdiInfo->ciDevice.Magenta.y   = 0;
  GdiInfo->ciDevice.Magenta.Y   = 0;
  GdiInfo->ciDevice.Yellow.x    = 0;
  GdiInfo->ciDevice.Yellow.y    = 0;
  GdiInfo->ciDevice.Yellow.Y    = 0;

  GdiInfo->ciDevice.MagentaInCyanDye    = 0;
  GdiInfo->ciDevice.YellowInCyanDye     = 0;
  GdiInfo->ciDevice.CyanInMagentaDye    = 0;
  GdiInfo->ciDevice.YellowInMagentaDye  = 0;
  GdiInfo->ciDevice.CyanInYellowDye     = 0;
  GdiInfo->ciDevice.MagentaInYellowDye  = 0;

  GdiInfo->ulDevicePelsDPI  = 0;   // For printers only
  GdiInfo->ulPrimaryOrder   = PRIMARY_ORDER_CBA;

  GdiInfo->ulHTPatternSize  = HT_PATSIZE_4x4_M;
  GdiInfo->flHTFlags        = HT_FLAG_ADDITIVE_PRIMS;

  *DevInfo = mHvDispDrvDevInfo;

  if (HvDispPdev->CurrentBitsPerPixel == 8) {

  } else {
    GdiInfo->ulNumColors = (ULONG) (-1);
    GdiInfo->ulNumPalReg = 0;

    if (HvDispPdev->CurrentBitsPerPixel == 16) {
      GdiInfo->ulHTOutputFormat = HT_FORMAT_16BPP;
      DevInfo->iDitherFormat    = BMF_16BPP;
    }
    else if (HvDispPdev->CurrentBitsPerPixel == 24) {
      GdiInfo->ulHTOutputFormat = HT_FORMAT_24BPP;
      DevInfo->iDitherFormat    = BMF_24BPP;
    }
    else
    {
      GdiInfo->ulHTOutputFormat = HT_FORMAT_32BPP;
      DevInfo->iDitherFormat    = BMF_32BPP;
    }
  }

  EngFreeMem(modeInfo);
  return TRUE;
}
