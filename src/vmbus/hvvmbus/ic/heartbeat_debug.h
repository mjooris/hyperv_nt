//
// heartbeat_debug.h
// Hyper-V Heartbeat driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_HEARTBEAT_DEBUG_
#define _HV_HEARTBEAT_DEBUG_

#include <ntdef.h>

//
// Debug print function.
//
#if DBG
extern ULONG gHeartbeatDebugLevel;
#define HvDebugPrint(level, fmt, ...) { \
  if (level <= gHeartbeatDebugLevel) { DbgPrint(__FUNCTION__ "(): " fmt "\n", ##__VA_ARGS__); } \
}
#else
#define HvDebugPrint(level, fmt, ...)
#endif

#endif
