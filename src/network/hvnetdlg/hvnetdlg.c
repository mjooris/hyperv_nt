//
// hvnetdlg.c
// Hyper-V network driver dialog DLL
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include <windows.h>
#include <devioctl.h>

#include "hvdev.h"
#include "vmbusdev.h"

#define GUID_STR_LEN          36
#define MAX_NET_ADAPTERS      64    // Maximum in Gen2, but the max in Gen1 has been 8 for some time.
#define NET_ADAPTER_STR_LEN   (GUID_STR_LEN + 3) // GUID string + two quotes + 1 comma

#define NET_LIST_STR_LEN      ((MAX_NET_ADAPTERS * NET_ADAPTER_STR_LEN) + sizeof ("{}"))

//
// Text buffer used for wsprintf.
//
static CHAR mTextBuffer[NET_LIST_STR_LEN];
static HV_GUID mNetworkDevId = VMBUS_ID_NETWORK;

BOOL
GetNextHvNetworkDevice(
  IN  DWORD   cArgs,
  IN  LPSTR   Args[],
  OUT LPSTR   *TextOut
  )
{
  HANDLE                      vmbusHandle;
  VMBUS_GET_NEXT_DEV_PARAMS   ioParams;
  VMBUS_GET_NEXT_DEV_RESULT   ioResult;
  DWORD                       length;
  BOOL                        result;

  //
  // Open the VMBus device.
  //
  vmbusHandle = CreateFileA(
    HV_VMBUS_FILE_DEVICE_NAME,
    GENERIC_READ | GENERIC_WRITE,
    0,
    NULL,
    OPEN_EXISTING,
    FILE_ATTRIBUTE_NORMAL,
    NULL
  );
  if (vmbusHandle == INVALID_HANDLE_VALUE) {
    *TextOut = "{\"NO\",\"Failed to connect to VMBus device\"}";
    return TRUE;
  }

  //
  // Get next network device.
  //
  ioParams.StartChannelId = 0;
  CopyMemory(&ioParams.ChannelType, &mNetworkDevId, sizeof (ioParams.ChannelType));
  result = DeviceIoControl(
    vmbusHandle,
    IOCTL_VMBUS_GET_NEXT_DEV,
    &ioParams,
    sizeof (ioParams),
    &ioResult,
    sizeof (ioResult),
    &length,
    NULL
  );
  if (!result) {
    wsprintfA(mTextBuffer, "{\"NO\",\"VMBus I/O control failed, LastError=%d\"}", GetLastError());
    *TextOut = mTextBuffer;

    CloseHandle(vmbusHandle);
    return TRUE;
  }

  //
  // Format result for calling INF.
  //
  wsprintfA(mTextBuffer, "{\"YES\",\"%u\",\"%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X\"}",
    ioResult.ChannelId, ioResult.ChannelInstanceId.Data1,
    ioResult.ChannelInstanceId.Data2, ioResult.ChannelInstanceId.Data3,
    ioResult.ChannelInstanceId.Data4[0], ioResult.ChannelInstanceId.Data4[1],
    ioResult.ChannelInstanceId.Data4[2], ioResult.ChannelInstanceId.Data4[3],
    ioResult.ChannelInstanceId.Data4[4], ioResult.ChannelInstanceId.Data4[5],
    ioResult.ChannelInstanceId.Data4[6], ioResult.ChannelInstanceId.Data4[7]
  );
  *TextOut = mTextBuffer;

  CloseHandle(vmbusHandle);
  return TRUE;
}

BOOL
GetHvNetworkDeviceList(
  IN  DWORD   cArgs,
  IN  LPSTR   Args[],
  OUT LPSTR   *TextOut
  )
{
  HANDLE                      vmbusHandle;
  VMBUS_GET_NEXT_DEV_PARAMS   ioParams;
  VMBUS_GET_NEXT_DEV_RESULT   ioResult;
  DWORD                       length;
  BOOL                        result;
  DWORD                       netAdapterCount;
  PSTR                        textBufferPtr;                       

  //
  // Open the VMBus device.
  //
  vmbusHandle = CreateFileA(
    HV_VMBUS_FILE_DEVICE_NAME,
    GENERIC_READ | GENERIC_WRITE,
    0,
    NULL,
    OPEN_EXISTING,
    FILE_ATTRIBUTE_NORMAL,
    NULL
  );
  if (vmbusHandle == INVALID_HANDLE_VALUE) {
    *TextOut = "{\"NO\",\"Failed to connect to VMBus device\"}";
    return TRUE;
  }

  textBufferPtr = mTextBuffer;
  textBufferPtr += wsprintfA(textBufferPtr, "{");

  netAdapterCount = 0;
  ioParams.StartChannelId = 0;
  CopyMemory(&ioParams.ChannelType, &mNetworkDevId, sizeof (ioParams.ChannelType));
  while (TRUE) {
    //
    // Get next network device.
    //
    result = DeviceIoControl(
      vmbusHandle,
      IOCTL_VMBUS_GET_NEXT_DEV,
      &ioParams,
      sizeof (ioParams),
      &ioResult,
      sizeof (ioResult),
      &length,
      NULL
    );
    if (!result) {
      wsprintfA(mTextBuffer, "{\"NO\",\"VMBus I/O control failed, LastError=%d\"}", GetLastError());
      *TextOut = mTextBuffer;

      CloseHandle(vmbusHandle);
      return TRUE;
    }

    if (!ioResult.Valid) {
      break;
    }

    //
    // Append instance ID to buffer.
    //
    if (netAdapterCount > 0) {
      textBufferPtr += wsprintfA(textBufferPtr, ",");
    }
    textBufferPtr += wsprintfA(textBufferPtr, "\"%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X\"",
      ioResult.ChannelInstanceId.Data1,
      ioResult.ChannelInstanceId.Data2, ioResult.ChannelInstanceId.Data3,
      ioResult.ChannelInstanceId.Data4[0], ioResult.ChannelInstanceId.Data4[1],
      ioResult.ChannelInstanceId.Data4[2], ioResult.ChannelInstanceId.Data4[3],
      ioResult.ChannelInstanceId.Data4[4], ioResult.ChannelInstanceId.Data4[5],
      ioResult.ChannelInstanceId.Data4[6], ioResult.ChannelInstanceId.Data4[7]
    );

    netAdapterCount++;
    ioParams.StartChannelId = ioResult.ChannelId + 1;
  }

  if (netAdapterCount == 0) {
    *TextOut = "{\"NO\",\"No Hyper-V network adapters present\"}";
    return TRUE;
  }

  wsprintfA(textBufferPtr, "}");
  *TextOut = mTextBuffer;

  CloseHandle(vmbusHandle);
  return TRUE;
}
