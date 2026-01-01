//
// vmbus.c
// Hyper-V VMBus driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvvmbus.h"

/// @brief Interrupt service routine handling SynIC interrupts.
/// @param Interrupt A pointer to the interrupt object.
/// @param VmbusData A pointer to the VMBus driver context.
/// @return TRUE if the interrupt was handled; otherwise FALSE.
BOOLEAN
HvpIsrSynicInterrupt(
  IN PKINTERRUPT Interrupt,
  IN PHVVMBUS_DATA VmbusData
  )
{
  // Check for a new VMBus message and invoke the DPC if there is.
  if (VmbusData->SynIcMessagePage->MessageSlots[VMBUS_INTERRUPT_MESSAGE].MessageType != HvMessageTypeNone) {
    KeInsertQueueDpc(&VmbusData->MessageDpc, NULL, NULL);
  }

  return TRUE;
}

NTSTATUS
HvpSynicInit(
  IN OUT PHVVMBUS_DATA VmbusData
  )
{
  ULONGLONG         msrValue;
  PHYSICAL_ADDRESS  physAddress;
  NTSTATUS          ntStatus;

  VmbusData->SharableVector = FALSE;
  VmbusData->SaveFloatState = FALSE;

    // Allocate memory for messages and event flags.
  VmbusData->SynIcMessagePage = MmAllocateContiguousMemory(PAGE_SIZE, gMaxDmaAddr);
  if (VmbusData->SynIcMessagePage == NULL) {
    return STATUS_INSUFFICIENT_RESOURCES;
  }
  VmbusData->SynIcEventFlags = MmAllocateContiguousMemory(PAGE_SIZE, gMaxDmaAddr);
  if (VmbusData->SynIcEventFlags == NULL) {
    MmFreeContiguousMemory(VmbusData->SynIcMessagePage);
    VmbusData->SynIcMessagePage = NULL;
    return STATUS_INSUFFICIENT_RESOURCES;
  }

  // Get interrupt vector.
  VmbusData->InterruptVector = HalGetInterruptVector(
    Internal,
    0,
    HV_SYNIC_INTERRUPT,
    HV_SYNIC_INTERRUPT,
    &VmbusData->InterruptLevel,
    &VmbusData->InterruptAffinity
  );
  if (VmbusData->InterruptVector == 0) {
    MmFreeContiguousMemory(VmbusData->SynIcMessagePage);
    MmFreeContiguousMemory(VmbusData->SynIcEventFlags);
    VmbusData->SynIcMessagePage = NULL;
    VmbusData->SynIcEventFlags = NULL;
    return STATUS_INVALID_PARAMETER;
  }

  HvKdPrint("Hyper-V interrupt vector: 0x%X, level: %u, affinity: %u",
    VmbusData->InterruptVector,
    VmbusData->InterruptLevel,
    VmbusData->InterruptAffinity
  );

  // Configure interrupt service.
  // The VMBS ACPI device specifies edge IRQ 5, but technically any free IRQ can be used.
  ntStatus = IoConnectInterrupt(
    &VmbusData->InterruptObject,
    (PKSERVICE_ROUTINE) HvpIsrSynicInterrupt,
    VmbusData,
    NULL,
    VmbusData->InterruptVector,
    VmbusData->InterruptLevel,
    VmbusData->InterruptLevel,
    Latched,
    VmbusData->SharableVector,
    VmbusData->InterruptAffinity,
    VmbusData->SaveFloatState
  );
  if (!NT_SUCCESS(ntStatus)) {
    MmFreeContiguousMemory(VmbusData->SynIcMessagePage);
    MmFreeContiguousMemory(VmbusData->SynIcEventFlags);
    VmbusData->SynIcMessagePage = NULL;
    VmbusData->SynIcEventFlags = NULL;
    return ntStatus;
  }

  // Configure SIMP and SIEFP MSRs.
  physAddress = MmGetPhysicalAddress(VmbusData->SynIcMessagePage);
  HvKdPrint("SIMP at %p (physical 0x%X)", VmbusData->SynIcMessagePage, physAddress.LowPart);

  msrValue = __readmsr(HV_MSR_SIMP) & HV_MSR_SIMP_RSVD_MASK;
  msrValue |= (physAddress.QuadPart & HV_MSR_SIMP_BASE_MASK) | HV_MSR_SIMP_ENABLE;
  __writemsr(HV_MSR_SIMP, msrValue);

  physAddress = MmGetPhysicalAddress(VmbusData->SynIcEventFlags);
  HvKdPrint("SIEFP at %p (physical 0x%X)", VmbusData->SynIcEventFlags, physAddress.LowPart);

  msrValue = __readmsr(HV_MSR_SIEFP) & HV_MSR_SIEFP_RSVD_MASK;
  msrValue |= (physAddress.QuadPart & HV_MSR_SIEFP_BASE_MASK) | HV_MSR_SIEFP_ENABLE;
  __writemsr(HV_MSR_SIEFP, msrValue);

  // Configure interrupt vectors for VMBus messages/timer.
  msrValue = __readmsr(HV_MSR_SINT + VMBUS_INTERRUPT_MESSAGE) & HV_MSR_SINT_RSVD_MASK;
  msrValue |= VmbusData->InterruptVector | HV_MSR_SINT_AUTOEOI;
  __writemsr(HV_MSR_SINT + VMBUS_INTERRUPT_MESSAGE, msrValue);
  msrValue = __readmsr(HV_MSR_SINT + VMBUS_INTERRUPT_TIMER) & HV_MSR_SINT_RSVD_MASK;
  msrValue |= VmbusData->InterruptVector;
  __writemsr(HV_MSR_SINT + VMBUS_INTERRUPT_TIMER, msrValue);

  // Enable the SynIC.
  msrValue = __readmsr(HV_MSR_SCONTROL) & HV_MSR_SCONTROL_RSVD_MASK;
  msrValue |= HV_MSR_SCONTROL_ENABLE;
  __writemsr(HV_MSR_SCONTROL, msrValue);

  return STATUS_SUCCESS;
}

VOID
HvpSynicCleanup(
  IN OUT PHVVMBUS_DATA VmbusData
  )
{
  ULONGLONG             msrValue;

  // Disable the SynIC.
  msrValue = __readmsr(HV_MSR_SCONTROL) & HV_MSR_SCONTROL_RSVD_MASK;
  __writemsr(HV_MSR_SCONTROL, msrValue);

  // Mask interrupt vectors for VMBus messages/timer.
  msrValue = __readmsr(HV_MSR_SINT + VMBUS_INTERRUPT_MESSAGE) & HV_MSR_SINT_RSVD_MASK;
  msrValue |= HV_MSR_SINT_MASKED;
  __writemsr(HV_MSR_SINT + VMBUS_INTERRUPT_MESSAGE, msrValue);
  msrValue = __readmsr(HV_MSR_SINT + VMBUS_INTERRUPT_TIMER) & HV_MSR_SINT_RSVD_MASK;
  msrValue |= HV_MSR_SINT_MASKED;
  __writemsr(HV_MSR_SINT + VMBUS_INTERRUPT_TIMER, msrValue);

  // Disable SIMP and SIEFP MSRs.
  msrValue = __readmsr(HV_MSR_SIMP) & HV_MSR_SIMP_RSVD_MASK;
  __writemsr(HV_MSR_SIMP, msrValue);
  msrValue = __readmsr(HV_MSR_SIEFP) & HV_MSR_SIEFP_RSVD_MASK;
  __writemsr(HV_MSR_SIEFP, msrValue);

  // Disconnect interrupt.
  IoDisconnectInterrupt(VmbusData->InterruptObject);

  // Free SIMP and SIEFP.
  MmFreeContiguousMemory(VmbusData->SynIcMessagePage);
  MmFreeContiguousMemory(VmbusData->SynIcEventFlags);
  VmbusData->SynIcMessagePage = NULL;
  VmbusData->SynIcEventFlags = NULL;
}

VOID
HvpSynicEom(
  IN PHVVMBUS_DATA VmbusData
  )
{
  // Zero out current message and send EOM if there is a pending one.
  // Hyper-V will not trigger another interrupt until this has been completed.
  VmbusData->SynIcMessagePage->MessageSlots[VMBUS_INTERRUPT_MESSAGE].MessageType = HvMessageTypeNone;
  if (VmbusData->SynIcMessagePage->MessageSlots[VMBUS_INTERRUPT_MESSAGE].MessageFlags.MessagePending) {
    __writemsr(HV_MSR_EOM, 0);
  }
}
