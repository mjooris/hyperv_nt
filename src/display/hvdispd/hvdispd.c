//
// hvdispd.c
// Hyper-V display driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvdispd.h"

static DRVFN mHvDispDrvFuncTable[] = {
  { INDEX_DrvEnablePDEV,            (PFN) DrvEnablePDEV       },
  { INDEX_DrvCompletePDEV,          (PFN) DrvCompletePDEV     },
  { INDEX_DrvDisablePDEV,           (PFN) DrvDisablePDEV      },
  { INDEX_DrvEnableSurface,         (PFN) DrvEnableSurface    },
  { INDEX_DrvDisableSurface,        (PFN) DrvDisableSurface   },
  { INDEX_DrvAssertMode,            (PFN) DrvAssertMode       },
  { INDEX_DrvSetPointerShape,       (PFN) DrvSetPointerShape  },
  { INDEX_DrvMovePointer,           (PFN) DrvMovePointer      },
  { INDEX_DrvGetModes,              (PFN) DrvGetModes         }
};

BOOL
APIENTRY
DrvEnableDriver(
  IN  ULONG           iEngineVersion,
  IN  ULONG           cj,
  OUT DRVENABLEDATA   *pded
  )
{
  HvDispDrvDbgPrint(1, "Enable driver (ver: 0x%X, sz: 0x%X)", iEngineVersion, cj);

  //
  // Populate the driver enable data.
  //
  if (cj >= sizeof (ULONG)) {
    pded->iDriverVersion = DDI_DRIVER_VERSION;
  }
  if (cj >= (sizeof (ULONG) * 2)) {
    pded->c = ARRSIZE(mHvDispDrvFuncTable);
  }
  if (cj >= sizeof (DRVENABLEDATA)) {
    pded->pdrvfn = mHvDispDrvFuncTable;
  }

  return TRUE;
}

VOID
APIENTRY
DrvDisableDriver(
  VOID
  )
{
  //
  // No action.
  //
}

DHPDEV
APIENTRY
DrvEnablePDEV(
  IN  DEVMODEW  *pdm,
  IN  LPWSTR    pwszLogAddress,
  IN  ULONG     cPat,
  OUT HSURF     *phsurfPatterns,
  IN  ULONG     cjCaps,
  OUT ULONG     *pdevcaps,
  IN  ULONG     cjDevInfo,
  OUT DEVINFO   *pdi,
#ifdef HV_NT3_DISPLAY_DRV
  IN  PWSTR     pwszDataFile,
  IN  PWSTR     pwszDeviceName,
#else
  IN  HDEV      hdev,
  IN  LPWSTR    pwszDeviceName,
#endif
  IN  HANDLE    hDriver
  )
{
  PHV_DISP_PDEV   hvDispPdev;
  GDIINFO         gdiInfo;
  DEVINFO         devInfo;

  HvDispDrvDbgPrint(1, "Enable PDEV (mode: 0x%X, handle: 0x%X)", pdm, hDriver);

  //
  // Allocate the physical device data and store the screen handle.
  //
  hvDispPdev = (PHV_DISP_PDEV) ALLOC_BUFFER(sizeof (*hvDispPdev));
  if (hvDispPdev == NULL) {
    HvDispDrvDbgPrint(0, "Failed to allocate driver data");
    return NULL;
  }
  memset(hvDispPdev, 0, sizeof (*hvDispPdev));
  hvDispPdev->DriverHandle = hDriver;

  //
  // Initialize the driver data.
  //
  if (!HvpDispDrvInit(hvDispPdev, pdm, &gdiInfo, &devInfo)) {
    HvDispDrvDbgPrint(0, "Failed to initialize driver data");
    FREE_BUFFER(hvDispPdev);
    return NULL;
  }

  //
  // Initialize pointer data.
  //
  if (!HvpDispDrvInitPointer(hvDispPdev, &devInfo)) {
    HvDispDrvDbgPrint(0, "Failed to initialize pointer data");
  }

  //
  // Initialize the palette data.
  //
  if (!HvpDispDInitPalette(hvDispPdev, &devInfo)) {
    HvDispDrvDbgPrint(0, "Failed to initialize palette data");
    FREE_BUFFER(hvDispPdev);
    return NULL;
  }

  //
  // Copy the device and GDI info to caller buffers.
  //
  memcpy(pdevcaps, &gdiInfo, min(cjCaps, sizeof (gdiInfo)));
  memcpy(pdi, &devInfo, min(cjDevInfo, sizeof (devInfo)));

  return (DHPDEV) hvDispPdev;
}

VOID
APIENTRY
DrvCompletePDEV(
  IN DHPDEV   dhpdev,
  IN HDEV     hdev
  )
{
  HvDispDrvDbgPrint(1, "Complete PDEV (hpdev: 0x%X, hdev: 0x%X)", dhpdev, hdev);
  ((PHV_DISP_PDEV) dhpdev)->EngineHdev = hdev;
}

VOID
APIENTRY
DrvDisablePDEV(
  IN DHPDEV   dhpdev
  )
{
  HvDispDrvDbgPrint(1, "Disable PDEV (hpdev: 0x%X)", dhpdev);
  HvpDispDFreePalette((PHV_DISP_PDEV) dhpdev);
  FREE_BUFFER(dhpdev);
}

HSURF
APIENTRY
DrvEnableSurface(
  IN DHPDEV   dhpdev
  )
{
  PHV_DISP_PDEV   hvDispPdev;
  HSURF           hsurf;
  SIZEL           size;
  ULONG           bitmapType;
  FLONG           hooks;

  HvDispDrvDbgPrint(1, "Enable surface (hpdev: 0x%X)", dhpdev);

  hvDispPdev = (PHV_DISP_PDEV) dhpdev;

  if (!HvpDispDrvInitSurface(hvDispPdev, TRUE)) {
    HvDispDrvDbgPrint(0, "Failed to initialize the surface");
    return NULL;
  }

  size.cx = hvDispPdev->CurrentWidth;
  size.cy = hvDispPdev->CurrentHeight;

  if (hvDispPdev->CurrentBitsPerPixel == 32) {
    bitmapType = BMF_32BPP;
    hooks      = HOOKS_BMF32BPP;
  } else {
    bitmapType = BMF_16BPP;
    hooks      = HOOKS_BMF16BPP;
  }

  //
  // Create the bitmap.
  //
  hsurf = (HSURF) EngCreateBitmap(
    size,
    hvDispPdev->CurrentStride,
    bitmapType,
    (hvDispPdev->CurrentStride > 0) ? BMF_TOPDOWN : 0,
    hvDispPdev->FramebufferBase
  );
  if (hsurf == NULL) {
    HvDispDrvDbgPrint(0, "Failed to create bitmap");
    return NULL;
  }

  //
  // Associate the bitmap with the engine.
  //
  if (!EngAssociateSurface(hsurf, hvDispPdev->EngineHdev, hooks)) {
    HvDispDrvDbgPrint(0, "Failed to associate bitmap");
    EngDeleteSurface(hsurf);
    return NULL;
  }

  HvDispDrvDbgPrint(1, "Created surface: 0x%X", hsurf);

  hvDispPdev->EngineHsurf = hsurf;
  return hsurf;
}

VOID
APIENTRY
DrvDisableSurface(
  IN DHPDEV   dhpdev
  )
{
  PHV_DISP_PDEV hvDispPdev;

  HvDispDrvDbgPrint(1, "Disable surface (hpdev: 0x%X)", dhpdev);

  hvDispPdev = (PHV_DISP_PDEV) dhpdev;

  EngDeleteSurface(hvDispPdev->EngineHsurf);
  HvpDispDrvDeleteSurface(hvDispPdev);
  hvDispPdev->EngineHsurf = NULL;
}

#ifdef HV_NT3_DISPLAY_DRV
VOID
#else
BOOL
#endif
APIENTRY
DrvAssertMode(
  IN DHPDEV   dhpdev,
  IN BOOL     bEnable
  )
{
  PHV_DISP_PDEV hvDispPdev;
  DWORD         returnedLength;
  DWORD         result;

  HvDispDrvDbgPrint(1, "Assert %u (hpdev: 0x%X)", bEnable, dhpdev);

  hvDispPdev = (PHV_DISP_PDEV) dhpdev;

  if (bEnable) {
#ifndef HV_NT3_DISPLAY_DRV
    return
#endif
    HvpDispDrvInitSurface(hvDispPdev, FALSE);
  } else {
    result = DEVIOCONTROL(
      hvDispPdev->DriverHandle,
      IOCTL_VIDEO_RESET_DEVICE,
      NULL,
      0,
      NULL,
      0,
      &returnedLength
    );
    if (!DEVIOCONTROL_SUCCESS(result)) {
      HvDispDrvDbgPrint(0, "Failed to reset device (0x%X)", result);
#ifndef HV_NT3_DISPLAY_DRV
      return FALSE;
#endif
    }
  }

#ifndef HV_NT3_DISPLAY_DRV
  return TRUE;
#endif
}

ULONG
APIENTRY
DrvGetModes(
  IN  HANDLE    hDriver,
  IN  ULONG     cjSize,
  OUT DEVMODEW  *pdm
  )
{
  PVIDEO_MODE_INFORMATION   modeInfo;
  PVIDEO_MODE_INFORMATION   modePtr;
  ULONG                     numModes;
  ULONG                     outputLength;
  ULONG                     modeInfoLength;
  ULONG                     numOutputModes;

  HvDispDrvDbgPrint(1, "Get modes (h: 0x%X, sz: 0x%X)", hDriver, cjSize);

  //
  // Get the available modes from the miniport.
  //
  numModes = HvpDispDrvGetAvailableModes(hDriver, &modeInfo, &modeInfoLength);
  if (numModes == 0) {
    HvDispDrvDbgPrint(0, "Failed to get available modes");
    return 0;
  }

  if (pdm == NULL) {
    outputLength = numModes * (sizeof (*pdm) + DRIVER_EXTRA_SIZE);
  } else {
    outputLength = 0;

    numOutputModes = cjSize / (sizeof (*pdm) + DRIVER_EXTRA_SIZE);
    modePtr = modeInfo;
    for (ULONG i = 0; i < numModes; i++) {
      if (modePtr->Length != 0) {
        if (numOutputModes == 0) {
          break;
        }

        memset(pdm, 0, sizeof (*pdm));
        memcpy(pdm->dmDeviceName, DLL_NAME, sizeof (DLL_NAME));

        pdm->dmSpecVersion      = DM_SPECVERSION;
        pdm->dmDriverVersion    = DM_SPECVERSION;
        pdm->dmSize             = sizeof (*pdm);
        pdm->dmDriverExtra      = DRIVER_EXTRA_SIZE;
        pdm->dmBitsPerPel       = modePtr->NumberOfPlanes * modePtr->BitsPerPlane;
        pdm->dmPelsWidth        = modePtr->VisScreenWidth;
        pdm->dmPelsHeight       = modePtr->VisScreenHeight;
        pdm->dmDisplayFrequency = modePtr->Frequency;
        pdm->dmDisplayFlags     = 0;
        pdm->dmFields           = DM_BITSPERPEL | DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY | DM_DISPLAYFLAGS;

        numOutputModes--;
        pdm           = (LPDEVMODEW)(((ULONG) pdm) + sizeof (*pdm) + DRIVER_EXTRA_SIZE);
        outputLength += sizeof (*pdm) + DRIVER_EXTRA_SIZE;
      }

      modePtr = (PVIDEO_MODE_INFORMATION) (((PUCHAR)modePtr) + modeInfoLength);
    }
  }

  FREE_BUFFER(modeInfo);
  return outputLength;
}

ULONG
APIENTRY
DrvSetPointerShape(
  IN  SURFOBJ   *pso,
  IN  SURFOBJ   *psoMask,
  IN  SURFOBJ   *psoColor,
  IN  XLATEOBJ  *pxlo,
  IN  LONG      xHot,
  IN  LONG      yHot,
  IN  LONG      x,
  IN  LONG      y,
  OUT RECTL     *prcl,
  IN  FLONG     fl
  )
{
  PHV_DISP_PDEV   hvDispPdev;
  DWORD           returnedLength;
  BOOL            ptrSetResult;
  DWORD           result;

  HvDispDrvDbgPrint(2, "Set pointer (surf: 0x%X, mask: 0x%X, color: 0x%X)", pso, psoMask, psoColor);
  HvDispDrvDbgPrint(2, "            (x: %d, y: %d, hx: %d, hy: %d, fl: 0x%X)", x, y, xHot, yHot, fl);

  hvDispPdev = (PHV_DISP_PDEV) pso->dhpdev;

  //
  // Ensure the hardware pointer is supported by the miniport.
  //
  if (hvDispPdev->PointerAttrs == NULL) {
    return SPS_ERROR;
  }

  //
  // If no mask, hide the pointer.
  //
  if (psoMask == NULL) {
    result = DEVIOCONTROL(
      hvDispPdev->DriverHandle,
      IOCTL_VIDEO_DISABLE_POINTER,
      NULL,
      0,
      NULL,
      0,
      &returnedLength
    );
    if (!DEVIOCONTROL_SUCCESS(result)) {
      HvDispDrvDbgPrint(0, "Failed to disable pointer");
    }

    return SPS_DECLINE;
  }

  //
  // Set the pointer shape.
  //
  ptrSetResult = HvpDispDrvSetPointer(
    hvDispPdev,
    psoMask,
    psoColor,
    pxlo,
    x,
    y,
    xHot,
    yHot,
    fl
  );
  if (!ptrSetResult) {
    HvDispDrvDbgPrint(0, "Failed to set pointer shape");
    if (hvDispPdev->PointerHwActive) {
      hvDispPdev->PointerHwActive = FALSE;
      result = DEVIOCONTROL(
        hvDispPdev->DriverHandle,
        IOCTL_VIDEO_DISABLE_POINTER,
        NULL,
        0,
        NULL,
        0,
        &returnedLength
      );
      if (!DEVIOCONTROL_SUCCESS(result)) {
        HvDispDrvDbgPrint(0, "Failed to disable pointer");
      }
    }

    return SPS_DECLINE;
  }

  hvDispPdev->PointerHwActive = TRUE;
  return SPS_ACCEPT_NOEXCLUDE;
}

VOID
APIENTRY
DrvMovePointer(
  IN SURFOBJ  *pso,
  IN LONG     x,
  IN LONG     y,
  IN RECTL    *prcl
  )
{
  PHV_DISP_PDEV           hvDispPdev;
  VIDEO_POINTER_POSITION  pointerPos;
  DWORD                   returnedLength;
  DWORD                   result;

  HvDispDrvDbgPrint(3, "Move pointer (s: 0x%X, x: %d, y: %d, r: 0x%X)", pso, x, y, prcl);

  hvDispPdev = (PHV_DISP_PDEV) pso->dhpdev;

  if (x == -1) {
    //
    // -1, -1 indicates to hide the pointer.
    //
    result = DEVIOCONTROL(
      hvDispPdev->DriverHandle,
      IOCTL_VIDEO_DISABLE_POINTER,
      NULL,
      0,
      NULL,
      0,
      &returnedLength
    );
    if (!DEVIOCONTROL_SUCCESS(result)) {
      HvDispDrvDbgPrint(0, "Failed to disable pointer");
    }
  } else {
    //
    // Send new pointer position to miniport driver.
    //
    pointerPos.Column = ((SHORT) x) - ((SHORT) hvDispPdev->PointerHotSpot.x);
    pointerPos.Row    = ((SHORT) y) - ((SHORT) hvDispPdev->PointerHotSpot.y);

    result = DEVIOCONTROL(
      hvDispPdev->DriverHandle,
      IOCTL_VIDEO_SET_POINTER_POSITION,
      &pointerPos,
      sizeof (pointerPos),
      NULL,
      0,
      &returnedLength
    );
    if (!DEVIOCONTROL_SUCCESS(result)) {
      HvDispDrvDbgPrint(0, "Failed to set pointer position");
    }
  }
}

#pragma function(memset)
void *  __cdecl memset(void *ptr, int value, size_t num) {
    if (ptr == NULL) {
        return NULL; // Safety check
    }

    CHAR *p = (UCHAR *)ptr; // Work with bytes
    for (size_t i = 0; i < num; i++) {
        p[i] = (UCHAR)value;
    }
    return ptr;
}

#pragma function(memcpy)
void *  __cdecl memcpy(void *dest, const void *src, size_t num) {
    if (dest == NULL || src == NULL) {
        return NULL; // Safety check
    }

    UCHAR *d = (UCHAR *)dest;
    const UCHAR *s = (const UCHAR *)src;

    for (size_t i = 0; i < num; i++) {
        d[i] = s[i];
    }
    return dest;
}
