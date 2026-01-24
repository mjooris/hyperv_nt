//
// hvvmbus.c
// Hyper-V VMBus driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvvmbus.h"
#include "ic/hvic.h"

/// @brief Represents the maximum 32-bit DMA address.
const PHYSICAL_ADDRESS gMaxDmaAddr = { .QuadPart = MAXULONG };

/// @brief VMBus create/close dispatch function.
/// @param DeviceObject A pointer to the device object.
/// @param Irp A pointer to the request packet.
/// @return Always STATUS_SUCCESS.
NTSTATUS
HvVmbusDispatchCreateClose(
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

/// @brief Hyper-V VMBus driver entry point.
/// @param DriverObject A pointer to the driver object.
/// @param RegistryPath The registry path for this driver.
/// @return STATUS_SUCCESS if the driver was successfully initialized.
NTSTATUS
DriverEntry(
  PDRIVER_OBJECT DriverObject,
  PUNICODE_STRING RegistryPath
  )
{
  PHVVMBUS_DATA   vmbusData;
  UNICODE_STRING  ntUnicodeString;
  NTSTATUS        ntStatus;

  HvDbgPrint("Hyper-V VMBus driver starting");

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

  // Enable the hypercall interface.
  ntStatus = HvpHypercallInit(vmbusData);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  // Create Unicode device name.
  RtlInitUnicodeString(&ntUnicodeString, HV_VMBUS_ROOT_PATH);

  // Create VMBus device object.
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
    return ntStatus;
  }
  vmbusData->DeviceObject->DeviceExtension = vmbusData;

  DriverObject->MajorFunction[IRP_MJ_CREATE]  = HvVmbusDispatchCreateClose;
  DriverObject->MajorFunction[IRP_MJ_CLOSE]   = HvVmbusDispatchCreateClose;

  // Initialize the VMBus.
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
    HvDbgPrint("Failed to initialize integration components (0x%X)", ntStatus);
  }

  HvDbgPrint("Hyper-V VMBus driver started");
  return STATUS_SUCCESS;
}
