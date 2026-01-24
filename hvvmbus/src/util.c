//
// util.c
// Hyper-V VMBus driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvvmbus.h"
#include "cpuid.h"

/// @brief Checks the current platform for Hyper-V presence.
/// @return STATUS_SUCCESS if the current platform is Hyper-V.
HYPERV_API
NTSTATUS
HvDetectHyperV(
  VOID
  )
{
  int regs[4];
  ULONG maxHvLeaf;

  HvDbgPrint("Checking for Hyper-V");

  // Ensure this is a virtualized platform.
  // NT can run on platforms without CPUID, but just assume it's there.
  __cpuid(regs, CPUID_LEAF_FEATURE);
  if ((regs[REG_ECX] & BIT31) == 0) {
    HvDbgPrint("Not on a hypervisor, features: 0x%X 0x%X 0x%X", regs[REG_EBX], regs[REG_ECX], regs[REG_EDX]);
    return STATUS_INVALID_PARAMETER;
  }

  // Get max hypervisor leaf.
  __cpuid(regs, CPUID_LEAF_HYPERVISOR);
  maxHvLeaf = regs[REG_EAX];
  if (maxHvLeaf < CPUID_LEAF_HV_LIMITS) {
    HvDbgPrint("Not on Hyper-V, max HV leaf: 0x%X", maxHvLeaf);
    return STATUS_INVALID_PARAMETER;
  }
  __cpuid(regs, CPUID_LEAF_HV_INTID);
  if (regs[REG_EAX] != CPUID_HV_ID) {
    HvDbgPrint("Not on Hyper-V, HV ID: 0x%X", regs[REG_EAX]);
    return STATUS_INVALID_PARAMETER;
  }

  // Get Hyper-V version.
  __cpuid(regs, CPUID_LEAF_HV_SYSID);
  HvDbgPrint("Hyper-V version: %d.%d.%d [SP%d]", regs[REG_EBX] >> 16, regs[REG_EBX] & 0xFFFF, regs[REG_EAX], regs[REG_ECX]);
  return STATUS_SUCCESS;
}

HYPERV_API
VOID
HvGetHyperVFeatures(
  VOID
  )
{
  int regs[4];

  // Get Hyper-V features.
  __cpuid(regs, CPUID_LEAF_HV_FEATURE);
  HvDbgPrint("Hyper-V features: 0x%X 0x%X 0x%X 0x%X", regs[REG_EAX], regs[REG_EBX], regs[REG_ECX], regs[REG_EDX]);
  __cpuid(regs, CPUID_LEAF_HV_RECOMMENDS);
  HvDbgPrint("Hyper-V recommendations: 0x%X 0x%X 0x%X 0x%X", regs[REG_EAX], regs[REG_EBX], regs[REG_ECX], regs[REG_EDX]);
  __cpuid(regs, CPUID_LEAF_HV_LIMITS);
  HvDbgPrint("Hyper-V limits: %d virtual CPUs, %d logical CPUs, %d interrupts", regs[REG_EAX], regs[REG_EBX], regs[REG_ECX]);
}

VOID
HvpSetGuestId(
  VOID
  )
{
  HV_GUEST_ID   guestId;

  // Windows NT prior to version 4.0 does not export PsGetVersion.
  // PsGetVersion does not exist at all prior to 3.51.
  //
  // Just report as NT 4.0 here always.
  // Version information is mainly reported via KVP, which can be done much later when the registry has been configured.
  guestId.IsOpenSource = 0;
  guestId.ClosedSource.MajorVersion = 4;
  guestId.ClosedSource.MinorVersion = 0;
  guestId.ClosedSource.BuildNumber = 1381;
  guestId.ClosedSource.ServiceVersion = 0;
  guestId.ClosedSource.OsId     = HV_OS_ID_WINDOWSNT;
  guestId.ClosedSource.VendorId = HV_VENDOR_ID_MICROSOFT;

  // Set guest identification MSR.
  __writemsr(HV_MSR_GUEST, guestId.Value);
}

HYPERV_API
NTSTATUS
HvAllocateBuffer(
  IN  ULONG     Length,
  OUT PVOID     *Buffer,
  OUT PMDL      *Mdl OPTIONAL
  )
{
  *Buffer = ExAllocatePool(NonPagedPool, Length);
  if (*Buffer == NULL) {
    return STATUS_INSUFFICIENT_RESOURCES;
  }

  if (Mdl != NULL) {
    *Mdl = IoAllocateMdl(*Buffer, Length, FALSE, FALSE, NULL);
    if (*Mdl == NULL) {
      ExFreePool(*Buffer);
      *Buffer = NULL;
      return STATUS_INSUFFICIENT_RESOURCES;
    }

    MmBuildMdlForNonPagedPool(*Mdl);
  }

  return STATUS_SUCCESS;
}

HYPERV_API
VOID
HvFreeBuffer(
  IN PVOID    Buffer,
  IN PMDL     Mdl OPTIONAL
  )
{
  if (Mdl != NULL) {
    IoFreeMdl(Mdl);
  }
  ExFreePool(Buffer);
}

HYPERV_API
VOID
HvInitializeEvent(
  IN PHV_EVENT  Event
  )
{
  KeInitializeEvent(&Event->Event, SynchronizationEvent, FALSE);
}

HYPERV_API
VOID
HvResetEvent(
  IN PHV_EVENT  Event
  )
{
  KeResetEvent(&Event->Event);
}

HYPERV_API
VOID
HvSetEvent(
  IN PHV_EVENT  Event
  )
{
  KeSetEvent(&Event->Event, (KPRIORITY) 0, FALSE);
}

HYPERV_API
BOOLEAN
HvWaitEvent(
  IN PHV_EVENT  Event,
  IN ULONG      MsToWait
  )
{
  LARGE_INTEGER timeout;
  NTSTATUS      ntStatus;

  timeout.QuadPart = -(MsToWait * 10000LL);
  ntStatus = KeWaitForSingleObject(
    &Event->Event,
    Executive,
    KernelMode,
    FALSE,
    (MsToWait > 0) ? &timeout : NULL
  );

  return (ntStatus == STATUS_SUCCESS);
}
