//
// pointer.c
// Hyper-V display driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvdispd.h"

BOOL
HvpDispDrvCopyMonoPointer(
  IN PHV_DISP_PDEV  HvDispPdev,
  IN SURFOBJ        *SurfaceMask
  )
{
  ULONG width;
  ULONG height;
  ULONG widthInBytes;
  LONG  srcDelta;
  PBYTE srcAndPtr;
  PBYTE srcXorPtr;
  LONG  dstDelta;
  PBYTE dstAndPtr;
  PBYTE dstXorPtr;

  //
  // Surface height accounts for both masks, get actual height.
  //
  width        = SurfaceMask->sizlBitmap.cx;
  height       = SurfaceMask->sizlBitmap.cy / 2;
  widthInBytes = (width + 7) / 8;

  HvDispDrvDbgPrint(2, "Monochrome pointer: %ux%u (stride: 0x%X) delta: %d, fmt: 0x%X, type: 0x%X, bmp: 0x%X",
    width, height, widthInBytes, SurfaceMask->lDelta, SurfaceMask->iBitmapFormat, SurfaceMask->iType, SurfaceMask->fjBitmap);

  //
  // Ensure the pointer is not too large for the buffer.
  //
  if ((width > HvDispPdev->PointerCaps.MaxWidth) || (height > HvDispPdev->PointerCaps.MaxHeight)) {
    HvDispDrvDbgPrint(0, "Invalid monochrome pointer size");
    return FALSE;
  }

  //
  // Ensure pointer is in the right format.
  //
  if ((SurfaceMask->iBitmapFormat != BMF_1BPP) || (SurfaceMask->iType != STYPE_BITMAP)) {
    HvDispDrvDbgPrint(0, "Invalid monochrome pointer format");
    return FALSE;
  }

  HvDispPdev->PointerAttrs->Width        = width;
  HvDispPdev->PointerAttrs->Height       = height;
  HvDispPdev->PointerAttrs->WidthInBytes = widthInBytes;

  dstAndPtr = HvDispPdev->PointerAttrs->Pixels;
  dstXorPtr = dstAndPtr + (widthInBytes * height);

  //
  // Fully set the destination AND mask and zero the XOR mask.
  //
  RtlFillMemory(dstAndPtr, widthInBytes * height, 0xFF);
  RtlZeroMemory(dstXorPtr, widthInBytes * height);

  srcDelta  = SurfaceMask->lDelta;
  srcAndPtr = (PBYTE) SurfaceMask->pvBits;
  srcXorPtr = srcAndPtr + (height * srcDelta);
  dstDelta  = widthInBytes;

  for (ULONG y = 0; y < height; y++) {
    RtlCopyMemory(dstAndPtr, srcAndPtr, widthInBytes);
    RtlCopyMemory(dstXorPtr, srcXorPtr, widthInBytes);

    srcAndPtr += srcDelta;
    srcXorPtr += srcDelta;
    dstAndPtr += dstDelta;
    dstXorPtr += dstDelta;
  }

  return TRUE;
}

BOOL
HvpDispDrvCopyColorPointer(
  IN PHV_DISP_PDEV  HvDispPdev,
  IN SURFOBJ        *SurfaceMask,
  IN SURFOBJ        *SurfaceColor,
  IN XLATEOBJ       *TranslateColor
  )
{
  ULONG width;
  ULONG height;
  ULONG widthInBytes;

  LONG    srcClrDelta;
  LONG    srcAndDelta;
  PBYTE   srcClrPtr;
  PULONG  srcClrRowPtr;
  PBYTE   srcAndPtr;
  PBYTE   srcAndRowPtr;
  UCHAR   srcAndByte;

  LONG    dstDelta;
  PBYTE   dstPtr;
  PULONG  dstRowPtr;

  width        = SurfaceColor->sizlBitmap.cx;
  height       = SurfaceColor->sizlBitmap.cy;
  widthInBytes = SurfaceColor->lDelta;

  HvDispDrvDbgPrint(2, "Color pointer: %ux%u (stride: 0x%X) mdelta: %d, mfmt: 0x%X, mtype: 0x%X, mbmp: 0x%X",
    width, height, widthInBytes, SurfaceMask->lDelta, SurfaceMask->iBitmapFormat, SurfaceMask->iType, SurfaceMask->fjBitmap);
  HvDispDrvDbgPrint(2, "  cdelta: %d, cfmt: 0x%X, ctype: 0x%X, cbmp: 0x%X",
    SurfaceColor->lDelta, SurfaceColor->iBitmapFormat, SurfaceColor->iType, SurfaceColor->fjBitmap);
  HvDispDrvDbgPrint(2, "  xlate fl: 0x%X, srcType: 0x%X, dstType: 0x%X, entries: %u",
    TranslateColor->flXlate, TranslateColor->iSrcType, TranslateColor->iDstType, TranslateColor->cEntries);

  //
  // Ensure the pointer is not too large for the buffer.
  //
  if ((width > HvDispPdev->PointerCaps.MaxWidth) || (height > HvDispPdev->PointerCaps.MaxHeight)) {
    HvDispDrvDbgPrint(0, "Invalid color pointer size");
    return FALSE;
  }

  //
  // Ensure pointer is in the right format.
  //
  if ((SurfaceMask->sizlBitmap.cx != width) || ((SurfaceMask->sizlBitmap.cy / 2) != height) ||
    (SurfaceMask->iBitmapFormat != BMF_1BPP) || (SurfaceMask->iType != STYPE_BITMAP) ||
    (SurfaceColor->iType != STYPE_BITMAP)) {
    HvDispDrvDbgPrint(0, "Invalid color pointer format");
    return FALSE;
  }

  //
  // TODO: Handle source smaller than 32-bits.
  //
  if (SurfaceColor->iBitmapFormat != BMF_32BPP) {
    HvDispDrvDbgPrint(0, "Non-32 bpp pointer");
    return FALSE;
  }

  HvDispPdev->PointerAttrs->Width        = width;
  HvDispPdev->PointerAttrs->Height       = height;
  HvDispPdev->PointerAttrs->WidthInBytes = widthInBytes;

  //
  // Calculate the delta offset for both surfaces.
  //
  srcClrDelta = SurfaceColor->lDelta;
  srcAndDelta = SurfaceMask->lDelta;

  srcClrPtr = (PBYTE) SurfaceColor->pvBits;
  srcAndPtr = (PBYTE) SurfaceMask->pvBits;

  //
  // Hyper-V expects color pointers to be top down,
  // however the topdown flag seems to actually indicate bottom up here.
  //
  // Flip the source so the pointer appears correct when the miniport copies it over.
  //
  if (SurfaceColor->fjBitmap & BMF_TOPDOWN) {
    srcClrPtr += srcClrDelta * (height - 1);
    srcAndPtr += srcAndDelta * (height - 1);

    srcClrDelta = -srcClrDelta;
    srcAndDelta = -srcAndDelta;
  }

  dstDelta = widthInBytes;
  dstPtr   = HvDispPdev->PointerAttrs->Pixels;

  //
  // Copy pixels to buffer.
  //
  for (ULONG y = 0; y < height; y++) {
    srcClrRowPtr = (PULONG) srcClrPtr;
    srcAndRowPtr = srcAndPtr;
    dstRowPtr    = (PULONG) dstPtr;

    for (ULONG x = 0; x < width; x++) {
      if (!(x & 0x7)) {
        srcAndByte = *(srcAndRowPtr++);
      }

      //
      // Copy pixel data.
      //
      *dstRowPtr = *srcClrRowPtr | 0xFF000000;
      if (srcAndByte & 0x80) {
        if ((*srcClrRowPtr & 0x00FFFFFF) == 0x00000000) {
          // Full transparent pixel.
          *dstRowPtr = 0x00000000;
        } else if ((*srcClrRowPtr & 0x00FFFFFF) == 0x00FFFFFF) {
          // Hyper-V cannot handle inverted pixels in a color pointer, let GDI render this one.
          // TODO: on Windows 7 the driver seems to just render the black/white cursor;
          // Falling back to GDI works but will result in lag vs the hardware cursor.
          return FALSE;
        }
      }

      srcClrRowPtr++;
      dstRowPtr++;

      srcAndByte <<= 1;
    }

    srcClrPtr    += srcClrDelta;
    srcAndPtr    += srcAndDelta;
    dstPtr       += dstDelta;
  }

  return TRUE;
}

BOOL
HvpDispDrvSetPointer(
  IN PHV_DISP_PDEV  HvDispPdev,
  IN SURFOBJ        *SurfaceMask,
  IN SURFOBJ        *SurfaceColor,
  IN XLATEOBJ       *TranslateColor,
  IN LONG           X,
  IN LONG           Y,
  IN LONG           HotX,
  IN LONG           HotY,
  IN FLONG          Flags
  )
{
  DWORD   returnedLength;
  DWORD   result;

  if (SurfaceMask == NULL) {
    return FALSE;
  }

  //
  // Store the hotspot.
  //
  HvDispPdev->PointerHotSpot.x = HotX;
  HvDispPdev->PointerHotSpot.y = HotY;

  //
  // Convert the pointer image.
  //
  HvDispPdev->PointerAttrs->Flags = 0;
  if (SurfaceColor != NULL) {
    if ((HvDispPdev->PointerCaps.Flags & VIDEO_MODE_COLOR_POINTER) && HvpDispDrvCopyColorPointer(HvDispPdev, SurfaceMask, SurfaceColor, TranslateColor)) {
      HvDispPdev->PointerAttrs->Flags |= VIDEO_MODE_COLOR_POINTER;
    } else {
      return FALSE;
    }
  } else {
    if ((HvDispPdev->PointerCaps.Flags & VIDEO_MODE_MONO_POINTER) && HvpDispDrvCopyMonoPointer(HvDispPdev, SurfaceMask)) {
      HvDispPdev->PointerAttrs->Flags |= VIDEO_MODE_MONO_POINTER;
    } else {
      return FALSE;
    }
  }

  //
  // Configure pointer attributes.
  // Store hotpoint with enable bits.
  //
  HvDispPdev->PointerAttrs->Enable = 1 | ((HotX & 0xFF) << 16) | ((HotY & 0xFF) << 24);
  HvDispPdev->PointerAttrs->Column = (SHORT) X;
  HvDispPdev->PointerAttrs->Row    = (SHORT) Y;
  if ((X != -1) || (Y != -1)) {
    HvDispPdev->PointerAttrs->Column -= (SHORT) HvDispPdev->PointerHotSpot.x;
    HvDispPdev->PointerAttrs->Row    -= (SHORT) HvDispPdev->PointerHotSpot.y;
  }

  if (Flags & SPS_ANIMATESTART) {
    HvDispPdev->PointerAttrs->Flags |= VIDEO_MODE_ANIMATE_START;
  } else if (Flags & SPS_ANIMATEUPDATE) {
    HvDispPdev->PointerAttrs->Flags |= VIDEO_MODE_ANIMATE_UPDATE;
  }

  //
  // Send the new pointer shape to the miniport driver.
  //
  result = DEVIOCONTROL(
    HvDispPdev->DriverHandle,
    IOCTL_VIDEO_SET_POINTER_ATTR,
    HvDispPdev->PointerAttrs,
    HvDispPdev->PointerAttrsLength,
    NULL,
    0,
    &returnedLength
  );
  if (!DEVIOCONTROL_SUCCESS(result)) {
    HvDispDrvDbgPrint(0, "Failed to set pointer attributes (0x%X)", result);
    return FALSE;
  }

  return TRUE;
}

BOOL
HvpDispDrvInitPointer(
  IN PHV_DISP_PDEV  HvDispPdev,
  IN PDEVINFO       DevInfo
  )
{
  DWORD   returnedLength;
  DWORD   result;

  //
  // Buffer gets allocated when the screen surface is created.
  //
  HvDispPdev->PointerAttrs       = NULL;
  HvDispPdev->PointerAttrsLength = 0;

  //
  // Query the miniport driver's pointer support.
  //
  result = DEVIOCONTROL(
    HvDispPdev->DriverHandle,
    IOCTL_VIDEO_QUERY_POINTER_CAPABILITIES,
    &HvDispPdev->CurrentModeIndex,
    sizeof (HvDispPdev->CurrentModeIndex),
    &HvDispPdev->PointerCaps,
    sizeof (HvDispPdev->PointerCaps),
    &returnedLength
  );
  if (!DEVIOCONTROL_SUCCESS(result)) {
    HvDispDrvDbgPrint(0, "Failed to query pointer capabilities (0x%X)", result);
    return FALSE;
  }

  if (((HvDispPdev->PointerCaps.Flags & VIDEO_MODE_MONO_POINTER) == 0) &&
    ((HvDispPdev->PointerCaps.Flags & VIDEO_MODE_COLOR_POINTER) == 0)) {
    return FALSE;
  }

  //
  // Check if pointer supports asynchronous drawing.
  //
  if (HvDispPdev->PointerCaps.Flags & VIDEO_MODE_ASYNC_POINTER) {
    DevInfo->flGraphicsCaps |= GCAPS_ASYNCMOVE;
  } else {
    DevInfo->flGraphicsCaps &= ~(GCAPS_ASYNCMOVE);
  }

  return TRUE;
}
