//
// hvvmbus.c
// Hyper-V VMBus driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvvmbus.h"

/// @brief Represents the maximum 32-bit DMA address.
const PHYSICAL_ADDRESS gMaxDmaAddr = { .QuadPart = MAXULONG };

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
  NTSTATUS        ntStatus;

  HvKdPrint("Hyper-V VMBus driver starting");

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

  // Initialize the VMBus.
  ntStatus = HvpVmbusInit(vmbusData);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  HvKdPrint("Hyper-V VMBus driver started");
  return STATUS_SUCCESS;
}
