//
// hvdev.h
// Hyper-V shared driver definitions
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_DEV_
#define _HV_DEV_

#include "hyperv.h"

#define HV_VMBUS_FILE_DEVICE_NAME   "\\\\.\\hvvmbus"
#define FILE_DEVICE_HVVMBUS         0x00009F64

#define IOCTL_VMBUS_BASE 0x800

//
// VMBus get next device I/O control function.
//
#define IOCTL_VMBUS_GET_NEXT_DEV    CTL_CODE(FILE_DEVICE_HVVMBUS, IOCTL_VMBUS_BASE + 1, METHOD_BUFFERED, FILE_ANY_ACCESS)

typedef struct {
  ULONG     StartChannelId;
  HV_GUID   ChannelType;
} VMBUS_GET_NEXT_DEV_PARAMS, *PVMBUS_GET_NEXT_DEV_PARAMS;

typedef struct {
  BOOLEAN   Valid;
  ULONG     ChannelId;
  HV_GUID   ChannelInstanceId;
} VMBUS_GET_NEXT_DEV_RESULT, *PVMBUS_GET_NEXT_DEV_RESULT;


#endif
