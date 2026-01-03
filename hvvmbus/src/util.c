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
  ULONGLONG msrValue64;

  // Set guest identification MSR. TODO: actually report correct info.
  __writemsr(HV_MSR_GUEST, 0x0000000101000565ULL);
  HvDbgPrint("write guest OS MSR");

  msrValue64 = __readmsr(HV_MSR_GUEST);
  HvDbgPrint("Read guest OS MSR long 0x%llX", msrValue64);
}
