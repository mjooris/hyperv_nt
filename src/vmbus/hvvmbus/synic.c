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
  volatile PHV_SYNIC_EVENT_FLAGS vmbusSynIcEventFlags;

  // Check first bit in SynIC event flags indicating if there are one or more pending channel RX interrupts.
  vmbusSynIcEventFlags = &VmbusData->SynIcEventFlagsPage->Interrupts[VMBUS_INTERRUPT_MESSAGE];
  if (VmbusData->UseLegacyEventFlags) {
    if (InterlockedBitTestAndReset(vmbusSynIcEventFlags->Flags32, 0)) {
      // Check each VMBus channel for a pending interrupt and invoke DPC.
      for (ULONG i = 1; i < 256; i++) {
        if (InterlockedBitTestAndReset(VmbusData->VmbusRxEventFlags->Flags32, i)) {
          if (VmbusData->ChannelMap[i] != NULL) {
            KeInsertQueueDpc(&VmbusData->ChannelMap[i]->EventDpc, NULL, NULL);
          }
        }
      }
    }
  } else {
    for (ULONG i = 1; i < 256; i++) {
      if (InterlockedBitTestAndReset(vmbusSynIcEventFlags->Flags32, i)) { // TODO
      //  HvDbgPrint("Channel %u interrupt", i);
      }
    }
  }

  // Check for a new VMBus message and invoke the DPC if there is.
  if (VmbusData->SynIcMessagePage->Interrupts[VMBUS_INTERRUPT_MESSAGE].MessageType != HvMessageTypeNone) {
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
  VmbusData->SynIcMessagePage = MmAllocateContiguousMemory(sizeof (HV_SYNIC_MESSAGE_PAGE), gMaxDmaAddr);
  if (VmbusData->SynIcMessagePage == NULL) {
    return STATUS_INSUFFICIENT_RESOURCES;
  }
  VmbusData->SynIcEventFlagsPage = MmAllocateContiguousMemory(sizeof (HV_SYNIC_EVENT_FLAGS_PAGE), gMaxDmaAddr);
  if (VmbusData->SynIcEventFlagsPage == NULL) {
    MmFreeContiguousMemory(VmbusData->SynIcMessagePage);
    VmbusData->SynIcMessagePage = NULL;
    return STATUS_INSUFFICIENT_RESOURCES;
  }

  // Get interrupt vector.
  VmbusData->InterruptVector = HalGetInterruptVector(
    Isa,
    0,
    HV_SYNIC_INTERRUPT,
    HV_SYNIC_INTERRUPT,
    &VmbusData->InterruptLevel,
    &VmbusData->InterruptAffinity
  );
  if (VmbusData->InterruptVector == 0) {
    MmFreeContiguousMemory(VmbusData->SynIcMessagePage);
    MmFreeContiguousMemory(VmbusData->SynIcEventFlagsPage);
    VmbusData->SynIcMessagePage = NULL;
    VmbusData->SynIcEventFlagsPage = NULL;
    HvDebugPrint(0, "HalGetInterruptVector failed");
    return STATUS_INVALID_PARAMETER;
  }

  HvDebugPrint(1, "Hyper-V interrupt vector: 0x%X, level: %u, affinity: %u",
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
    MmFreeContiguousMemory(VmbusData->SynIcEventFlagsPage);
    VmbusData->SynIcMessagePage = NULL;
    VmbusData->SynIcEventFlagsPage = NULL;
    HvDebugPrint(1, "IoConnectInterrupt failed (0x%X)");
    return ntStatus;
  }

  // Configure SIMP and SIEFP MSRs.
  physAddress = MmGetPhysicalAddress(VmbusData->SynIcMessagePage);
  HvDebugPrint(1, "SIMP at %p (physical 0x%X)", VmbusData->SynIcMessagePage, physAddress.LowPart);

  msrValue = __readmsr(HV_MSR_SIMP) & HV_MSR_SIMP_RSVD_MASK;
  msrValue |= (physAddress.QuadPart & HV_MSR_SIMP_BASE_MASK) | HV_MSR_SIMP_ENABLE;
  __writemsr(HV_MSR_SIMP, msrValue);

  physAddress = MmGetPhysicalAddress(VmbusData->SynIcEventFlagsPage);
  HvDebugPrint(1, "SIEFP at %p (physical 0x%X)", VmbusData->SynIcEventFlagsPage, physAddress.LowPart);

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
  MmFreeContiguousMemory(VmbusData->SynIcEventFlagsPage);
  VmbusData->SynIcMessagePage = NULL;
  VmbusData->SynIcEventFlagsPage = NULL;
}

VOID
HvpSynicEom(
  IN PHVVMBUS_DATA VmbusData
  )
{
  // Zero out current message and send EOM if there is a pending one.
  // Hyper-V will not trigger another interrupt until this has been completed.
  VmbusData->SynIcMessagePage->Interrupts[VMBUS_INTERRUPT_MESSAGE].MessageType = HvMessageTypeNone;
  if (VmbusData->SynIcMessagePage->Interrupts[VMBUS_INTERRUPT_MESSAGE].MessageFlags.MessagePending) {
    __writemsr(HV_MSR_EOM, 0);
  }
}
