//
// palette.c
// Hyper-V display driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvdispd.h"

BOOL
HvpDispDInitPalette(
  IN PHV_DISP_PDEV  HvDispPdev,
  IN PDEVINFO       DevInfo
  )
{
  //
  // Create non-indexed palette.
  //
  HvDispPdev->PaletteHandle = EngCreatePalette(
    PAL_BITFIELDS,
    0,
    NULL,
    HvDispPdev->CurrentRedMask,
    HvDispPdev->CurrentGreenMask,
    HvDispPdev->CurrentBlueMask
  );
  if (HvDispPdev->PaletteHandle == NULL) {
    HvDispDrvDbgPrint(0, "Failed to initialize non-indexed palette");
    return FALSE;
  }

  DevInfo->hpalDefault = HvDispPdev->PaletteHandle;
  return TRUE;
}

VOID
HvpDispDFreePalette(
  IN PHV_DISP_PDEV  HvDispPdev
  )
{
  if (HvDispPdev->PaletteHandle) {
    EngDeletePalette(HvDispPdev->PaletteHandle);
    HvDispPdev->PaletteHandle = NULL;
  }
}
