//
// debug.c
// Hyper-V display driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvdispd.h"

#if DBG

ULONG gDebugLevel = 1;

VOID
HvpDispDrvDbgPrint(
  IN ULONG DebugPrintLevel,
  IN PCHAR DebugPrefix,
  IN PCHAR DebugMessage,
  ...
  )
{
  va_list ap;

  va_start(ap, DebugMessage);
  if (DebugPrintLevel <= gDebugLevel) {
    EngDebugPrint(DebugPrefix, DebugMessage, ap);
  }

  va_end(ap);
}

#endif
