//
// hvdispd.h
// Hyper-V display driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_DISPLAY_DRV_
#define _HV_DISPLAY_DRV_

#include <stddef.h>
#include <stdarg.h>

#ifdef HV_NT3_DISPLAY_DRV
#include <windows.h>
#else
#include <windef.h>
#include <wingdi.h>
#endif

#include <winddi.h>
#include <devioctl.h>
#include <ntddvdeo.h>

#include "hvdef.h"

// Name of the display driver DLL in Unicode.
#ifdef HV_NT3_DISPLAY_DRV
#define DLL_NAME        L"hvdispd3"
#else
#define DLL_NAME        L"hvdispd"
#endif

// Four byte tag (characters in reverse order) used for memory allocations.
#define ALLOC_TAG       'bfDD'

#define DRIVER_EXTRA_SIZE 0

#define HOOKS_BMF16BPP 0
#define HOOKS_BMF32BPP 0

#ifdef HV_NT3_DISPLAY_DRV
#define ALLOC_BUFFER(l)                           LocalAlloc(LMEM_FIXED | LMEM_ZEROINIT, (l))
#define FREE_BUFFER(b)                            LocalFree((b))
#define DEVIOCONTROL(h, c, ib, ibl, ob, obl, br)  DeviceIoControl((h), (c), (ib), (ibl), (ob), (obl), (br), NULL)
#define DEVIOCONTROL_SUCCESS(x)                   ((x) != 0)

#define GDI_DRIVER_VERSION                        0x3500
#else
#define ALLOC_BUFFER(l)                           EngAllocMem(0, (l), ALLOC_TAG)
#define FREE_BUFFER(b)                            EngFreeMem((b))
#define DEVIOCONTROL(h, c, ib, ibl, ob, obl, br)  EngDeviceIoControl((h), (c), (ib), (ibl), (ob), (obl), (br))
#define DEVIOCONTROL_SUCCESS(x)                   ((x) == 0)
#endif

//
// Display driver data.
//
typedef struct {
  HANDLE      DriverHandle;

  HDEV        EngineHdev;

  HSURF       EngineHsurf;

  ULONG       CurrentModeIndex;
  ULONG       CurrentWidth;
  ULONG       CurrentHeight;
  ULONG       CurrentBitsPerPixel;
  LONG        CurrentStride;
  FLONG       CurrentRedMask;
  FLONG       CurrentGreenMask;
  FLONG       CurrentBlueMask;

  PVOID       FramebufferBase;
  ULONG       FramebufferLength;

  // Handle to current palette.
  HPALETTE    PaletteHandle;

  // Pointer capabilites from miniport.
  VIDEO_POINTER_CAPABILITIES  PointerCaps;
  // Current pointer attributes.
  PVIDEO_POINTER_ATTRIBUTES   PointerAttrs;
  // Current pointer attributes length.
  DWORD                       PointerAttrsLength;
  // Current pointer hotspot.
  POINTL                      PointerHotSpot;
  // Hardware pointer is currently active.
  BOOL                        PointerHwActive;
} HV_DISP_PDEV, *PHV_DISP_PDEV;

//
// Debug functions.
//
#if DBG
extern ULONG gDebugLevel;

VOID
HvpDispDrvDbgPrint(
  IN ULONG DebugPrintLevel,
  IN PCHAR DebugMessage,
  ...
  );

#define HvDispDrvDbgPrint(level, fmt, ...) { HvpDispDrvDbgPrint(level, __FUNCTION__ "(): " fmt "\n", ##__VA_ARGS__); }
#else
#define HvDispDrvDbgPrint(level, fmt, ...)
#endif

//
// Palette functions.
//

BOOL
HvpDispDInitPalette(
  IN PHV_DISP_PDEV  HvDispPdev,
  IN PDEVINFO       DevInfo
  );

VOID
HvpDispDFreePalette(
  IN PHV_DISP_PDEV  HvDispPdev
  );

//
// Pointer functions.
//

BOOL
HvpDispDrvCopyMonoPointer(
  IN PHV_DISP_PDEV  HvDispPdev,
  IN SURFOBJ        *SurfaceMask
  );

BOOL
HvpDispDrvCopyColorPointer(
  IN PHV_DISP_PDEV  HvDispPdev,
  IN SURFOBJ        *SurfaceMask,
  IN SURFOBJ        *SurfaceColor,
  IN XLATEOBJ       *TranslateColor
  );

BOOL
HvpDispDrvSetPointer(
  IN PHV_DISP_PDEV  HvDispPdev,
  IN SURFOBJ        *SurfaceMask,
  IN SURFOBJ        *SurfaceColor,
  IN XLATEOBJ       *Translate,
  IN LONG           X,
  IN LONG           Y,
  IN LONG           HotX,
  IN LONG           HotY,
  IN FLONG          Flags
  );

BOOL
HvpDispDrvInitPointer(
  IN PHV_DISP_PDEV  HvDispPdev,
  IN PDEVINFO       DevInfo
  );

//
// Screen functions.
//
ULONG
HvpDispDrvGetAvailableModes(
  IN  HANDLE                    DriverHandle,
  OUT PVIDEO_MODE_INFORMATION   *ModeInfo,
  OUT ULONG                     *ModeInfoLength
  );

BOOL
HvpDispDrvInitSurface(
  IN PHV_DISP_PDEV  HvDispPdev,
  IN BOOL           First
  );

VOID
HvpDispDrvDeleteSurface(
  IN PHV_DISP_PDEV  HvDispPdev
  );

BOOL
HvpDispDrvInit(
  IN  PHV_DISP_PDEV HvDispPdev,
  IN  PDEVMODEW     DevMode,
  OUT GDIINFO       *GdiInfo,
  OUT DEVINFO       *DevInfo
  );

#endif
