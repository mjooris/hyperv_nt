//
// hvic_debug.h
// Hyper-V Integration Components driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_IC_DEBUG_
#define _HV_IC_DEBUG_

#include <ntdef.h>

//
// Debug print function.
//
#if DBG
extern ULONG gIcDebugLevel;
#define HvDebugPrint(level, fmt, ...) { \
  if (level <= gIcDebugLevel) { DbgPrint(__FUNCTION__ "(): " fmt "\n", ##__VA_ARGS__); } \
}
#else
#define HvDebugPrint(level, fmt, ...)
#endif

#endif
