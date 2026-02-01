//
// hvvmbus.c
// Hyper-V VMBus driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvvmbus.h"
#include "ic/hvic.h"

ULONG gVmbusDebugLevel = 0;

/// @brief Represents the maximum 32-bit DMA address.
const PHYSICAL_ADDRESS gMaxDmaAddr = { .QuadPart = MAXULONG };

NTSTATUS
HvpVmbusDispatchIoGetNextDevice(
  IN PDEVICE_OBJECT       DeviceObject,
  IN PIRP                 Irp
  )
{
  PIO_STACK_LOCATION            irpSp;
  PVMBUS_GET_NEXT_DEV_PARAMS    ioParams;
  PVMBUS_GET_NEXT_DEV_RESULT    ioResult;
  ULONG                         channelId;
  HV_HANDLE                     channelHandle;
  NTSTATUS                      ntStatus;

  irpSp     = IoGetCurrentIrpStackLocation(Irp);
  ioParams = (PVMBUS_GET_NEXT_DEV_PARAMS) Irp->AssociatedIrp.SystemBuffer;
  ioResult = (PVMBUS_GET_NEXT_DEV_RESULT) Irp->AssociatedIrp.SystemBuffer;

  if ((irpSp->Parameters.DeviceIoControl.InputBufferLength < sizeof (*ioParams)) ||
    (irpSp->Parameters.DeviceIoControl.OutputBufferLength < sizeof (*ioResult))) {
    return STATUS_INVALID_PARAMETER;
  }

  channelId = ioParams->StartChannelId;
  ntStatus = HvVmbusGetNextChannel(
    DeviceObject,
    &ioParams->ChannelType,
    &channelId,
    &channelHandle
  );
  if (!NT_SUCCESS(ntStatus) && (ntStatus != STATUS_NOT_FOUND)) {
    return ntStatus;
  }

  if (ntStatus != STATUS_NOT_FOUND) {
    ioResult->Valid     = TRUE;
    ioResult->ChannelId = channelId;
    HvVmbusChannelGetInstanceId(channelHandle, &ioResult->ChannelInstanceId);
  } else {
    ioResult->Valid = FALSE;
  }

  Irp->IoStatus.Information = sizeof (*ioResult);

  return STATUS_SUCCESS;
}

NTSTATUS
HvVmbusDispatchCreateClose(
  IN PDEVICE_OBJECT DeviceObject,
  IN PIRP Irp
  )
{
  HvDebugPrint(1, "Create/close IRP: 0x%X", Irp);

  // Complete request right away.
  Irp->IoStatus.Status = STATUS_SUCCESS;
  Irp->IoStatus.Information = 0;
  IoCompleteRequest(Irp, IO_NO_INCREMENT);

  return STATUS_SUCCESS;
}

NTSTATUS
HvVmbusDispatchDeviceControl(
  IN PDEVICE_OBJECT DeviceObject,
  IN PIRP           Irp
  )
{
  PHVVMBUS_DATA       vmbusData;
  PIO_STACK_LOCATION  irpSp;
  NTSTATUS            ntStatus;

  vmbusData = (PHVVMBUS_DATA) DeviceObject->DeviceExtension;

  Irp->IoStatus.Information = 0;
  irpSp                     = IoGetCurrentIrpStackLocation(Irp);
  ntStatus                  = STATUS_SUCCESS;

  HvDebugPrint(1, "I/O control code: 0x%X", irpSp->Parameters.DeviceIoControl.IoControlCode);
  switch (irpSp->Parameters.DeviceIoControl.IoControlCode) {
    case IOCTL_VMBUS_GET_NEXT_DEV:
      ntStatus = HvpVmbusDispatchIoGetNextDevice(DeviceObject, Irp);
      break;
  }

  Irp->IoStatus.Status = ntStatus;
  IoCompleteRequest(Irp, IO_NO_INCREMENT);

  return ntStatus;
}

NTSTATUS
DriverEntry(
  PDRIVER_OBJECT DriverObject,
  PUNICODE_STRING RegistryPath
  )
{
  PHVVMBUS_DATA   vmbusData;
  UNICODE_STRING  ntUnicodeString;
  UNICODE_STRING  win32UnicodeString;
  NTSTATUS        ntStatus;

#if DBG
  //
  // Get the debug level.
  //
  gVmbusDebugLevel = HvGetDebugLevel(RegistryPath, NULL);
#endif

  HvDebugPrint(1, "Hyper-V VMBus driver starting");

  // Ensure the driver is running on Hyper-V.
  ntStatus = HvDetectHyperV();
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }
  HvGetHyperVFeatures();
  HvpSetGuestId();

  vmbusData = ExAllocatePool(NonPagedPool, sizeof (HVVMBUS_DATA));
  if (vmbusData == NULL) {
    return STATUS_INSUFFICIENT_RESOURCES;
  }
  vmbusData->DriverObject = DriverObject;

  //
  // Enable the hypercall interface.
  //
  ntStatus = HvpHypercallInit(vmbusData);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  //
  // Create the device name strings.
  //
  RtlInitUnicodeString(&ntUnicodeString, HV_VMBUS_NT_DEVICE_NAME);
  RtlInitUnicodeString(&win32UnicodeString, HV_VMBUS_DOS_DEVICE_NAME);

  //
  // Create the NT VMBus device object.
  //
  ntStatus = IoCreateDevice(
    DriverObject,
    sizeof (HVVMBUS_DATA),
    &ntUnicodeString,
    FILE_DEVICE_HVVMBUS,
    0,
    FALSE,
    &vmbusData->DeviceObject
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvDebugPrint(0, "Failed to create device (0x%X)", ntStatus);
    return ntStatus;
  }
  vmbusData->DeviceObject->DeviceExtension = vmbusData;

  DriverObject->MajorFunction[IRP_MJ_CREATE]         = HvVmbusDispatchCreateClose;
  DriverObject->MajorFunction[IRP_MJ_CLOSE]          = HvVmbusDispatchCreateClose;
  DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = HvVmbusDispatchDeviceControl;

  //
  // Link up the VMBus device object into the Win32 namespace for use by userspace.
  //
  ntStatus = IoCreateSymbolicLink(&win32UnicodeString, &ntUnicodeString);
  if (!NT_SUCCESS(ntStatus)) {
    IoDeleteDevice(vmbusData->DeviceObject);
    HvDebugPrint(0, "Failed to create device link (0x%X)", ntStatus);
    return ntStatus;
  }

  //
  // Initialize the VMBus.
  //
  ntStatus = HvpVmbusInit(vmbusData);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  //
  // Initialize integration components.
  // These don't actually control any hardware and are part of the VMBus driver.
  //
  ntStatus = HvpIcInitialize(DriverObject, RegistryPath, vmbusData->DeviceObject);
  if (!NT_SUCCESS(ntStatus)) {
    HvDebugPrint(0, "Failed to initialize integration components (0x%X)", ntStatus);
  }

  HvDebugPrint(1, "Hyper-V VMBus driver started");
  return STATUS_SUCCESS;
}
