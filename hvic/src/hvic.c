//
// hvic.c
// Hyper-V Integration Components driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvic.h"
#include "heartbeat.h"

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
    HvDbgPrint("Invalid framework or message version count");
    return STATUS_INVALID_PARAMETER;
  }

  negotiateVersionCount = NegotiateMsg->FrameworkVersionCount + NegotiateMsg->MessageVersionCount;
  if (negotiateVersionCount < 2) {
    HvDbgPrint("Invalid total version count");
    return STATUS_INVALID_PARAMETER;
  }

  packetLength = NegotiateMsg->Header.DataLength + sizeof (NegotiateMsg->Header);
  // TODO implement length check

  // Match the highest supported framework version.
  foundFrameworkVersion = FALSE;
  for (ULONG i = 0; i < ARRAYSIZE(mHvIcFrameworkVersions); i++) {
    for (ULONG j = 0; i < NegotiateMsg->FrameworkVersionCount; i++) {
      HvDbgPrint("Checking framework version %u.%u against %u.%u",
        mHvIcFrameworkVersions[i].Major, mHvIcFrameworkVersions[i].Minor,
        NegotiateMsg->Versions[j].Major, NegotiateMsg->Versions[j].Minor);

      if ((mHvIcFrameworkVersions[i].Major == NegotiateMsg->Versions[j].Major) &&
        (mHvIcFrameworkVersions[i].Minor == NegotiateMsg->Versions[j].Minor)) {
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
    for (ULONG j = NegotiateMsg->FrameworkVersionCount; i < negotiateVersionCount; i++) {
      HvDbgPrint("Checking message version %u.%u against %u.%u",
        SupportedMessageVersions[i].Major, SupportedMessageVersions[i].Minor,
        NegotiateMsg->Versions[j].Major, NegotiateMsg->Versions[j].Minor);

      if ((SupportedMessageVersions[i].Major == NegotiateMsg->Versions[j].Major) &&
        (SupportedMessageVersions[i].Minor == NegotiateMsg->Versions[j].Minor)) {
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
    HvDbgPrint("Unsupported framework/message versions");
    NegotiateMsg->FrameworkVersionCount = 0;
    NegotiateMsg->MessageVersionCount   = 0;
    return STATUS_NOT_SUPPORTED;
  }

  HvDbgPrint("Found supported framework version %u.%u, message version %u.%u",
    frameworkVersion.Major, frameworkVersion.Minor,
    MessageVersion->Major, MessageVersion->Minor);

  NegotiateMsg->FrameworkVersionCount = 1;
  NegotiateMsg->MessageVersionCount   = 1;

  NegotiateMsg->Versions[0] = frameworkVersion;
  NegotiateMsg->Versions[1] = *MessageVersion;

  return STATUS_SUCCESS;
}

NTSTATUS
HvIcDispatchCreateClose(
  IN PDEVICE_OBJECT DeviceObject,
  IN PIRP Irp
  )
{
  HvDbgPrint("Create/close IRP: 0x%X", Irp);

  // Complete request right away.
  Irp->IoStatus.Status = STATUS_SUCCESS;
  Irp->IoStatus.Information = 0;
  IoCompleteRequest(Irp, IO_NO_INCREMENT);

  return STATUS_SUCCESS;
}

/// @brief Hyper-V Integration Components driver entry point.
/// @param DriverObject A pointer to the driver object.
/// @param RegistryPath The registry path for this driver.
/// @return STATUS_SUCCESS if the driver was successfully initialized.
NTSTATUS
DriverEntry(
  IN  PDRIVER_OBJECT  DriverObject,
  IN  PUNICODE_STRING RegistryPath
  )
{
  PDEVICE_OBJECT  vmbusDeviceObject;
  ULONG           channelId;
  PDEVICE_OBJECT  deviceObject;
  NTSTATUS        ntStatus;

  HvDbgPrint("Hyper-V IC driver starting");

  // Ensure the driver is running on Hyper-V.
  ntStatus = HvDetectHyperV();
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  // Get VMBus device object.
  ntStatus = HvVmbusGetDeviceObject(&vmbusDeviceObject);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  DriverObject->MajorFunction[IRP_MJ_CREATE]  = HvIcDispatchCreateClose;
  DriverObject->MajorFunction[IRP_MJ_CLOSE]   = HvIcDispatchCreateClose;

  // Initialize heartbeat.
  ntStatus = HvpHeartbeatInitialize(DriverObject, RegistryPath, vmbusDeviceObject);
  if (!NT_SUCCESS(ntStatus)) {
    HvDbgPrint("Failed to initialize heartbeat driver (0x%X)", ntStatus);
  }

  HvDbgPrint("Hyper-V IC driver started");
  return STATUS_SUCCESS;
}
