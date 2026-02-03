//
// debug.c
// Hyper-V display driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#if DBG

#include "hvdispd.h"

#ifdef HV_NT3_DISPLAY_DRV
#include "crt/stdio.h"
#endif

ULONG gDebugLevel = 0;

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
    char buffer[128];
    vsprintf(buffer, DebugMessage, ap);
    OutputDebugStringA(buffer);
#else
    EngDebugPrint("", DebugMessage, ap);
#endif
  }

  va_end(ap);
}

#endif
