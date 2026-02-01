//
// debug.c
// Hyper-V display driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvdispd.h"
#include <stdarg.h>

#if DBG

ULONG gDebugLevel = 1;

VOID
HvpDispDrvDbgPrint(
  IN ULONG DebugPrintLevel,
  IN PCHAR DebugMessage,
  ...
  )
{
  va_list ap;

  va_start(ap, DebugMessage);
  if (DebugPrintLevel <= gDebugLevel) {
#ifdef HV_NT3_DISPLAY_DRV
#else
    EngDebugPrint("", DebugMessage, ap);
#endif
  }

  va_end(ap);
}

#endif
