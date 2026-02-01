//
// hvic.c
// Hyper-V Integration Components driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvic.h"
#include "hvic_debug.h"

#include "heartbeat.h"

#if DBG
ULONG gIcDebugLevel = 0;
#endif

static VMBUS_VERSION mHvIcFrameworkVersions[] = {
  HV_IC_VERSION_V3,
  HV_IC_VERSION_2008
};

NTSTATUS
HvpIcProcessNegotiateMessage(
  IN  PHV_IC_MESSAGE_NEGOTIATE NegotiateMsg,
  IN  VMBUS_VERSION            SupportedMessageVersions[],
  IN  ULONG                    SupportedMessageVersionCount,
  OUT PVMBUS_VERSION           MessageVersion
  )
{
  ULONG         negotiateVersionCount;
  ULONG         packetLength;
  VMBUS_VERSION frameworkVersion;
  BOOLEAN       foundFrameworkVersion;
  BOOLEAN       foundMessageVersion;

  if ((NegotiateMsg->FrameworkVersionCount == 0) || (NegotiateMsg->MessageVersionCount == 0)) {
    HvDebugPrint(0, "Invalid framework or message version count");
    return STATUS_INVALID_PARAMETER;
  }

  negotiateVersionCount = NegotiateMsg->FrameworkVersionCount + NegotiateMsg->MessageVersionCount;
  if (negotiateVersionCount < 2) {
    HvDebugPrint(0, "Invalid total version count");
    return STATUS_INVALID_PARAMETER;
  }

  packetLength = NegotiateMsg->Header.DataLength + sizeof (NegotiateMsg->Header);
  // TODO implement length check

  // Match the highest supported framework version.
  foundFrameworkVersion = FALSE;
  for (ULONG i = 0; i < ARRSIZE(mHvIcFrameworkVersions); i++) {
    for (ULONG j = 0; j < NegotiateMsg->FrameworkVersionCount; j++) {
      HvDebugPrint(1, "Checking framework version %u.%u against %u.%u",
        GET_VMBUS_VERSION_MAJOR(mHvIcFrameworkVersions[i]), GET_VMBUS_VERSION_MINOR(mHvIcFrameworkVersions[i]),
        GET_VMBUS_VERSION_MAJOR(NegotiateMsg->Versions[j]), GET_VMBUS_VERSION_MINOR(NegotiateMsg->Versions[j]));

      if (mHvIcFrameworkVersions[i] == NegotiateMsg->Versions[j]) {
        frameworkVersion = NegotiateMsg->Versions[j];
        foundFrameworkVersion = TRUE;
        break;
      }
    }

    if (foundFrameworkVersion) {
      break;
    }
  }

  // Match the highest supported message version.
  foundMessageVersion = FALSE;
  for (ULONG i = 0; i < SupportedMessageVersionCount; i++) {
    for (ULONG j = NegotiateMsg->FrameworkVersionCount; j < negotiateVersionCount; j++) {
      HvDebugPrint(1, "Checking message version %u.%u against %u.%u",
        GET_VMBUS_VERSION_MAJOR(SupportedMessageVersions[i]), GET_VMBUS_VERSION_MINOR(SupportedMessageVersions[i]),
        GET_VMBUS_VERSION_MAJOR(NegotiateMsg->Versions[j]), GET_VMBUS_VERSION_MINOR(NegotiateMsg->Versions[j]));

      if (SupportedMessageVersions[i] == NegotiateMsg->Versions[j]) {
        *MessageVersion = NegotiateMsg->Versions[j];
        foundMessageVersion = TRUE;
        break;
      }
    }

    if (foundMessageVersion) {
      break;
    }
  }

  if (!foundFrameworkVersion || !foundMessageVersion) {
    HvDebugPrint(0, "Unsupported framework/message versions");
    NegotiateMsg->FrameworkVersionCount = 0;
    NegotiateMsg->MessageVersionCount   = 0;
    return STATUS_NOT_SUPPORTED;
  }

  HvDebugPrint(1, "Found supported framework version %u.%u, message version %u.%u",
    GET_VMBUS_VERSION_MAJOR(frameworkVersion), GET_VMBUS_VERSION_MINOR(frameworkVersion),
    GET_VMBUS_VERSION_MAJOR(*MessageVersion), GET_VMBUS_VERSION_MINOR(*MessageVersion));

  NegotiateMsg->FrameworkVersionCount = 1;
  NegotiateMsg->MessageVersionCount   = 1;

  NegotiateMsg->Versions[0] = frameworkVersion;
  NegotiateMsg->Versions[1] = *MessageVersion;

  return STATUS_SUCCESS;
}

NTSTATUS
HvpIcInitialize(
  IN PDRIVER_OBJECT   DriverObject,
  IN PUNICODE_STRING  RegistryPath,
  IN PDEVICE_OBJECT   VmbusDeviceObject
  )
{
  NTSTATUS        ntStatus;

#if DBG
  //
  // Get the debug level.
  //
  gIcDebugLevel = HvGetDebugLevel(RegistryPath, L"IcDebugLevel");
#endif

  HvDebugPrint(1, "Hyper-V IC driver starting");

  // Initialize heartbeat.
  ntStatus = HvpHeartbeatInitialize(DriverObject, RegistryPath, VmbusDeviceObject);
  if (!NT_SUCCESS(ntStatus)) {
    HvDebugPrint(0, "Failed to initialize heartbeat driver (0x%X)", ntStatus);
  }

  HvDebugPrint(1, "Hyper-V IC driver started");
  return STATUS_SUCCESS;
}
