//
// hypercall.c
// Hyper-V VMBus driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvvmbus.h"

NTSTATUS
HvpHypercallInit(
  IN OUT PHVVMBUS_DATA VmbusData
  )
{
  PHYSICAL_ADDRESS  hypercallAddress;
  ULONGLONG         msrValue;

  VmbusData->HypercallPage = MmAllocateContiguousMemory(PAGE_SIZE, gMaxDmaAddr);
  if (VmbusData->HypercallPage == NULL) {
    return STATUS_INSUFFICIENT_RESOURCES;
  }

  hypercallAddress = MmGetPhysicalAddress(VmbusData->HypercallPage);
  HvKdPrint("Hypercall page located at %p (physical: 0x%X)", VmbusData->HypercallPage, hypercallAddress.LowPart);

  // Configure hypercall MSR.
  msrValue = __readmsr(HV_MSR_HYPERCALL) & HV_MSR_HYPERCALL_RSVD_MASK;
  msrValue |= (hypercallAddress.QuadPart) | HV_MSR_HYPERCALL_ENABLE;
  __writemsr(HV_MSR_HYPERCALL, msrValue);

  // Verify hypercalls are enabled.
  msrValue = __readmsr(HV_MSR_HYPERCALL);
  if ((msrValue & HV_MSR_HYPERCALL_ENABLE) == 0) {
    HvKdPrint("Failed to enable hypercalls");
    MmFreeContiguousMemory(VmbusData->HypercallPage);
    VmbusData->HypercallPage = NULL;
    return STATUS_INVALID_DEVICE_STATE;
  }

  HvKdPrint("Hypercalls enabled");
  return STATUS_SUCCESS;
}

HVSTATUS
HvpHypercallPostMessage(
  IN PHVVMBUS_DATA VmbusData,
  IN PHYSICAL_ADDRESS MessageAddress
  )
{
  PVOID     hypercallPage;
  HVSTATUS  hvStatus;

  hypercallPage = VmbusData->HypercallPage;

  //
  // Perform post message hypercall.
  //
  // EDX:EAX: Hypercall input value.
  // EBX:ECX: Input parameters physical address.
  // EDI:ESI: Output parameters physical address (unused).
  //
  // On return:
  // EDX:EAX: Hypercall result value.
  //
  __asm {
    pusha

    xor edx, edx
    mov eax, HYPERCALL_POST_MESSAGE
    mov ebx, MessageAddress.HighPart
    mov ecx, MessageAddress.LowPart

    call hypercallPage

    mov hvStatus, ax

    popa
  }

  HvKdPrint("Post message hypercall status: 0x%X", hvStatus);
  return hvStatus;
}

HVSTATUS
HvpHypercallSignalEvent(
  IN PHVVMBUS_DATA VmbusData,
  IN PHYSICAL_ADDRESS MonitorParamAddress
  )
{
  PVOID     hypercallPage;
  HVSTATUS  hvStatus;

  hypercallPage = VmbusData->HypercallPage;

  //
  // Perform signal event hypercall.
  //
  // EDX:EAX: Hypercall input value.
  // EBX:ECX: Input parameters physical address.
  // EDI:ESI: Output parameters physical address (unused).
  //
  // On return:
  // EDX:EAX: Hypercall result value.
  //
  __asm {
    pusha

    xor edx, edx
    mov eax, HYPERCALL_SIGNAL_EVENT
    mov ebx, MonitorParamAddress.HighPart
    mov ecx, MonitorParamAddress.LowPart

    call hypercallPage

    mov hvStatus, ax

    popa
  }

  HvKdPrint("Signal event hypercall status: 0x%X", hvStatus);
  return hvStatus;
}
