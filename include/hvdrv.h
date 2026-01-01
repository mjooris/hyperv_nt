//
// hvdrv.h
// Hyper-V shared driver definitions
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_DRV_
#define _HV_DRV_

#include <ntdef.h>

#define BIT0  (1<<0)
#define BIT1  (1<<1)
#define BIT2  (1<<2)
#define BIT3  (1<<3)
#define BIT4  (1<<4)
#define BIT5  (1<<5)
#define BIT6  (1<<6)
#define BIT7  (1<<7)
#define BIT8  (1<<8)
#define BIT9  (1<<9)
#define BIT10 (1<<10)
#define BIT11 (1<<11)
#define BIT12 (1<<12)
#define BIT13 (1<<13)
#define BIT14 (1<<14)
#define BIT15 (1<<15)
#define BIT16 (1<<16)
#define BIT17 (1<<17)
#define BIT18 (1<<18)
#define BIT19 (1<<19)
#define BIT20 (1<<20)
#define BIT21 (1<<21)
#define BIT22 (1<<22)
#define BIT23 (1<<23)
#define BIT24 (1<<24)
#define BIT25 (1<<25)
#define BIT26 (1<<26)
#define BIT27 (1<<27)
#define BIT28 (1<<28)
#define BIT29 (1<<29)
#define BIT30 (1<<30)
#define BIT31 (1<<31)

#define BITRange(start, end) (                \
  ((((ULONG) 0xFFFFFFFF) << (31 - (end))) >> \
  ((31 - (end)) + (start))) <<                \
  (start)                                     \
)
#define BITRange64(start, end) (                \
  ((((ULONGLONG) 0xFFFFFFFFFFFFFFFF) << (63 - (end))) >> \
  ((63 - (end)) + (start))) <<                \
  (start)                                     \
)

#define ARRAYSIZE(x)      (sizeof (x) / sizeof (*(x)))

#if DBG
#define HvKdPrint(fmt, ...) { DbgPrint(__FUNCTION__ "(): " fmt "\n", ##__VA_ARGS__);}
#else
#define HvKdPrint(fmt, ...)
#endif

#ifdef HVVMBUS_EXPORT_API
#define HYPERV_API __declspec(dllexport)
#else
#define HYPERV_API __declspec(dllimport)
#endif

#define HV_VMBUS_ROOT_PATH        L"\\Device\\hvvmbus"
#define HV_VMBUS_CHANNEL_PATH     "\\Device\\hvchan%u"
#define FILE_DEVICE_HVVMBUS       0x00009F64
#define FILE_DEVICE_HVCHANNEL     0x00009F68

//
// Hyper-V util functions.
//

/// @brief Checks the current platform for Hyper-V presence.
/// @return STATUS_SUCCESS if the current platform is Hyper-V.
HYPERV_API
NTSTATUS
HvDetectHyperV(
  VOID
  );

HYPERV_API
VOID
HvGetHyperVFeatures(
  VOID
  );

// Not defined in NTDDK, but available.
NTSYSAPI
int
sprintf(
  char *s,
  const char *format,
  ...
  );

#endif
