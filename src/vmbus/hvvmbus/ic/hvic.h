//
// hvic.h
// Hyper-V Integration Components driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_IC_
#define _HV_IC_

#include <ntddk.h>

#include "hvdrv.h"
#include "vmbus.h"
#include "hyperv_ic.h"

/// @brief Processes a received IC negotiation message.
/// @param NegotiateMsg A pointer to the negotiation message.
/// @param SupportedMessageVersions An array of supported message versions.
/// @param SupportedMessageVersionCount The number of versions in SupportedMessageVersions.
/// @param MessageVersion A pointer to place the selected message version.
/// @return A status code indicating the function result.
NTSTATUS
HvpIcProcessNegotiateMessage(
  IN  PHV_IC_MESSAGE_NEGOTIATE NegotiateMsg,
  IN  HV_IC_VERSION            SupportedMessageVersions[],
  IN  ULONG                    SupportedMessageVersionCount,
  OUT PHV_IC_VERSION           MessageVersion
  );

NTSTATUS
HvpIcInitialize(
  IN PDRIVER_OBJECT   DriverObject,
  IN PUNICODE_STRING  RegistryPath,
  IN PDEVICE_OBJECT   VmbusDeviceObject
  );

#endif
